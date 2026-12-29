#include "install.h"
#include "resource.h"

#include <windows.h>
#include <bcrypt.h>
#include <compressapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

namespace {

// Release 1.0.0.62 of GOG, see docs/original-engine.md.
constexpr char kGameHash[] = "404c957666db7d63c8b9181f8b62b445478c607777641cc225d23474d8e9cbf5";
constexpr char kRendererHash[] = "88bc3af009f37f3f0ac9994da18cf1d92a4244560928cd7bf10626d45ff2f51a";
constexpr uint8_t kLargeAddresses = 0x20;   // flag of a program that can use 4 GB
constexpr wchar_t kOriginal[] = L"slash_original.dll", kSettings[] = L"dd_renderer.ini";
// The quest logic: that of GOG, with the fixes of the patch 1.0.0.34, and with our own repairs on top. The setups 0.1.3 to 0.1.6 had an earlier
// one of the patch. See docs/quest-fixes.md.
enum Quests { kPlain, kPatched, kRepaired };
constexpr const char *kStoryHashes[] = {"bbc55e6a343f46f9df94666ac0bb3bd24f3aa68ba354a899320c643a66add838", "9e39303931fb1b5337d116d66a9b03bf24c060e28e6b7971662de5e6a7dd7df6",
                                        "52f193d36499280de3d933cddbf365e0532cb74a61c8f08cd9215a5e446a27f7"};
constexpr int kStoryUp[] = {IDR_QUESTS, IDR_REPAIRS}, kStoryDown[] = {IDR_QUESTS_BACK, IDR_REPAIRS_BACK};     // from one to the next and back
constexpr char kEarlierStoryHash[] = "36b31655dda5c02323b4beca56ecf408726703c440ad9d79f7b38b5aace115a1";
constexpr wchar_t kStory[] = L"main\\startup\\story.000", kOldStory[] = L"main\\startup\\story.dd_original";
constexpr wchar_t kUnfinished[] = L"dd_setup.unfinished";   // lies in the copy until everything is done
constexpr wchar_t kBackup[] = L"dd_backup";     // in the game itself: the files as they were before
constexpr const wchar_t *kChanged[] = {L"div.exe", L"slash4.dll", L"config.div", L"slashed.cfg", L"slashed-software.cfg", L"init.cfg"};
constexpr wchar_t kAbsent[] = L".absent";      // in the backup, in place of a file that was not there

// False if the file is there but cannot be read, for example because a virus scanner holds it.
bool readAll(const fs::path &file, std::vector<uint8_t> &data) {
    data.clear();
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) return false;
    data.resize(static_cast<size_t>(in.tellg()));
    in.seekg(0);
    in.read(reinterpret_cast<char *>(data.data()), static_cast<std::streamsize>(data.size()));
    if (in) return true;
    data.clear();
    return false;
}

std::vector<uint8_t> read(const fs::path &file) {
    std::vector<uint8_t> data;
    readAll(file, data);
    return data;
}

// Complete or not at all: the old file stays until the new one is on the disk.
bool write(const fs::path &file, const void *data, size_t size) {
    const fs::path fresh = file.wstring() + L".dd_new";
    const HANDLE out = CreateFileW(fresh.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool good = WriteFile(out, data, static_cast<DWORD>(size), &written, nullptr) && written == size && FlushFileBuffers(out);
    CloseHandle(out);
    // Files of GOG may be read-only.
    const DWORD attributes = GetFileAttributesW(file.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES) SetFileAttributesW(file.c_str(), attributes & ~FILE_ATTRIBUTE_READONLY);
    if (good && MoveFileExW(fresh.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    if (attributes != INVALID_FILE_ATTRIBUTES) SetFileAttributesW(file.c_str(), attributes);
    DeleteFileW(fresh.c_str());
    return false;
}

std::string hashOf(const std::vector<uint8_t> &data) {
    uint8_t hash[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, const_cast<uint8_t *>(data.data()), static_cast<ULONG>(data.size()), hash, sizeof hash)) return {};
    std::string text;
    for (const uint8_t b : hash) {
        text += "0123456789abcdef"[b >> 4];
        text += "0123456789abcdef"[b & 15];
    }
    return text;
}

// The byte with the flag for large addresses, null if this is no program.
uint8_t *addressFlag(std::vector<uint8_t> &program) {
    if (program.size() < 0x40) return nullptr;
    int32_t header;
    memcpy(&header, program.data() + 0x3c, 4);
    if (header < 0 || size_t(header) + 24 > program.size() || memcmp(program.data() + header, "PE\0\0", 4)) return nullptr;
    return program.data() + header + 22;
}

fs::path known(const KNOWNFOLDERID &id) {
    wchar_t *text = nullptr;
    fs::path path;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &text))) path = text;
    CoTaskMemFree(text);
    return path;
}

// The renderer and the game know paths in the code page of Windows only.
bool plainPath(const fs::path &path) {
    BOOL lost = FALSE;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, path.c_str(), -1, nullptr, 0, nullptr, &lost);
    return !lost;
}

bool contains(const fs::path &outer, const fs::path &inner) {
    std::error_code error;
    const fs::path a = fs::weakly_canonical(outer, error), b = fs::weakly_canonical(inner, error);
    const auto lower = [](std::wstring text) {
        CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
        while (!text.empty() && (text.back() == L'\\' || text.back() == L'/')) text.pop_back();
        return text + L'\\';
    };
    return lower(b.wstring()).rfind(lower(a.wstring()), 0) == 0;
}

// The uninstaller of GOG knows the place of the installed game and would remove that instead of the copy. The shortcut leads there, too.
bool belongsToCopy(const fs::path &file) {
    std::wstring name = file.filename().wstring();
    CharLowerBuffW(name.data(), static_cast<DWORD>(name.size()));
    return name.rfind(L"unins", 0) != 0 && file.extension() != L".lnk";
}

std::wstring copyGame(const fs::path &from, const fs::path &to, bool quiet) {
    std::error_code error;
    fs::create_directories(to, error);
    if (error) return tr(L"The folder cannot be created: ", L"Der Ordner lässt sich nicht anlegen: ") + to.wstring();
    if (!write(to / kUnfinished, "", 0)) return tr(L"This folder cannot be written: ", L"In diesen Ordner lässt sich nicht schreiben: ") + to.wstring();
    ComPtr<IFileOperation> operation;
    ComPtr<IShellItem> target;
    HRESULT hr = CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&operation));
    if (SUCCEEDED(hr)) hr = SHCreateItemFromParsingName(to.c_str(), nullptr, IID_PPV_ARGS(&target));
    if (SUCCEEDED(hr)) hr = operation->SetOperationFlags(FOF_NOCONFIRMATION | FOF_NOCONFIRMMKDIR | FOF_NOERRORUI | (quiet ? FOF_SILENT : 0));
    for (const auto &entry : fs::directory_iterator(from, error)) {
        ComPtr<IShellItem> item;
        if (!belongsToCopy(entry.path())) continue;
        if (SUCCEEDED(hr)) hr = SHCreateItemFromParsingName(entry.path().c_str(), nullptr, IID_PPV_ARGS(&item));
        if (SUCCEEDED(hr)) hr = operation->CopyItem(item.Get(), target.Get(), nullptr, nullptr);
    }
    if (SUCCEEDED(hr)) hr = operation->PerformOperations();
    BOOL aborted = FALSE;
    if (SUCCEEDED(hr)) operation->GetAnyOperationsAborted(&aborted);
    if (aborted) return tr(L"Copying was stopped, or there is not enough space. Press Install again to go on.", L"Das Kopieren wurde abgebrochen, oder der Platz reicht nicht. Mit Installieren geht es weiter.");
    if (FAILED(hr) || error) return tr(L"The game could not be copied completely. Is there enough space?", L"Das Spiel wurde nicht vollständig kopiert. Ist genug Platz?");
    return {};
}

// Replaces the number after a key such as "width " at the start of a line.
void setNumber(std::string &text, const std::string &key, int value) {
    size_t at = text.compare(0, key.size(), key) ? text.find("\n" + key) : 0;
    if (at == std::string::npos) return;
    at = text.find(key, at) + key.size();
    text.replace(at, std::min(text.find_first_not_of("0123456789", at), text.size()) - at, std::to_string(value));
}

int numberOf(const std::string &text, const std::string &key) {
    const size_t at = text.compare(0, key.size(), key) ? text.find("\n" + key) : 0;
    return at == std::string::npos ? 0 : atoi(text.c_str() + text.find(key, at) + key.size());
}

bool sameFolder(const fs::path &a, const fs::path &b) { return contains(a, b) && contains(b, a); }

// What keeps us from changing the files in a folder, empty if nothing.
std::wstring locked(const fs::path &folder) {
    const fs::path trial = folder / L"dd_setup.trial";
    const HANDLE file = CreateFileW(trial.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return tr(L"Windows does not allow changes in the folder of the game. Under More options you can use a copy instead.",
                  L"Windows erlaubt im Ordner des Spiels keine Änderungen. Unter Mehr Optionen kannst du stattdessen eine Kopie nehmen.");
    CloseHandle(file);
    const HANDLE program = CreateFileW((folder / L"div.exe").c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (program == INVALID_HANDLE_VALUE && GetLastError() == ERROR_SHARING_VIOLATION) return tr(L"The game is running. Close it first.", L"Das Spiel läuft noch. Beende es zuerst.");
    if (program != INVALID_HANDLE_VALUE) CloseHandle(program);
    return {};
}

// Whether this is the known game, with or without our change.
bool checkProgram(std::vector<uint8_t> program) {
    uint8_t *flag = addressFlag(program);
    if (!flag) return false;
    *flag &= ~kLargeAddresses;
    return hashOf(program) == kGameHash;
}

// The program and the renderer of the game are known by their hashes, so they are only ever put back if they are right. Both empty if there is none.
std::vector<uint8_t> originalProgram(const fs::path &folder) {
    for (const fs::path &file : {folder / kBackup / L"div.exe", folder / L"div.exe"}) {
        std::vector<uint8_t> data = read(file);
        uint8_t *flag = addressFlag(data);
        if (!flag) continue;
        *flag &= ~kLargeAddresses;
        if (hashOf(data) == kGameHash) return data;
    }
    return {};
}

std::vector<uint8_t> originalRenderer(const fs::path &folder) {
    for (const fs::path &file : {folder / kBackup / L"slash4.dll", folder / kOriginal, folder / L"slash4.dll"}) {
        std::vector<uint8_t> data = read(file);
        if (hashOf(data) == kRendererHash) return data;
    }
    return {};
}

// Removes a folder with a backup, and nothing else that may lie in there.
void dropBackup(const fs::path &folder) {
    std::error_code error;
    for (const wchar_t *name : kChanged) {
        fs::remove(folder / name, error);
        fs::remove(folder / (std::wstring(name) + kAbsent), error);
    }
    fs::remove(folder, error);
}

// The folder gets its name when everything is in it, so it is complete or not there.
bool backUp(const fs::path &folder) {
    if (isInstalled(folder)) return true;
    const fs::path fresh = folder / (std::wstring(kBackup) + L".new");
    dropBackup(fresh);
    std::error_code error;
    fs::create_directories(fresh, error);
    for (const wchar_t *name : kChanged) {
        const bool there = fs::exists(folder / name, error);
        if (error) return false;
        if (!there) {
            if (!write(fresh / (std::wstring(name) + kAbsent), "", 0)) return false;
            continue;
        }
        std::vector<uint8_t> data, copy;
        if (!readAll(folder / name, data) || !write(fresh / name, data.data(), data.size()) || !readAll(fresh / name, copy) || copy != data) return false;
    }
    fs::rename(fresh, folder / kBackup, error);
    return !error;
}

// Every version of our renderer names its settings file.
bool isOurRenderer(const std::vector<uint8_t> &data) {
    constexpr char kMark[] = "dd_renderer.ini";
    return std::search(data.begin(), data.end(), std::begin(kMark), std::end(kMark) - 1) != data.end();
}

// Another version of the quest logic, made with one of the changes in this program (installer/quest-fixes.py). Empty if anything is wrong.
std::vector<uint8_t> changedStory(const std::vector<uint8_t> &old, int id, const char *wanted) {
    const HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    const HGLOBAL loaded = resource ? LoadResource(nullptr, resource) : nullptr;
    DECOMPRESSOR_HANDLE decompressor = nullptr;
    if (!loaded || !CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &decompressor)) return {};
    const DWORD packed = SizeofResource(nullptr, resource);
    SIZE_T size = 0;
    Decompress(decompressor, LockResource(loaded), packed, nullptr, 0, &size);
    std::vector<uint8_t> change(size);
    const bool good = size > 16 && Decompress(decompressor, LockResource(loaded), packed, change.data(), size, &size);
    CloseDecompressor(decompressor);
    if (!good) return {};
    uint32_t head[4];   // size of the result, steps, differences, new bytes
    memcpy(head, change.data(), sizeof head);
    if (sizeof head + 12ull * head[1] + head[2] + head[3] != size) return {};
    const uint8_t *step = change.data() + sizeof head, *difference = step + 12ull * head[1], *fresh = difference + head[2], *const end = fresh + head[3], *const middle = fresh;
    std::vector<uint8_t> out;
    out.reserve(head[0]);
    int64_t at = 0;
    for (; step != change.data() + sizeof head + 12ull * head[1]; step += 12) {
        int32_t part[3];    // bytes to add to the old ones, new bytes, way in the old file
        memcpy(part, step, sizeof part);
        if (part[0] < 0 || part[1] < 0 || part[0] > middle - difference || part[1] > end - fresh || at < 0 || at + part[0] > int64_t(old.size())) return {};
        for (int32_t i = 0; i < part[0]; ++i) out.push_back(static_cast<uint8_t>(old[size_t(at + i)] + difference[i]));
        out.insert(out.end(), fresh, fresh + part[1]);
        difference += part[0];
        fresh += part[1];
        at += int64_t(part[0]) + part[2];
    }
    return hashOf(out) == wanted ? out : std::vector<uint8_t>{};
}

// Place in kStoryHashes, -1 for any other version.
int questsIn(const std::vector<uint8_t> &story) {
    const auto found = std::find(std::begin(kStoryHashes), std::end(kStoryHashes), hashOf(story));
    return found == std::end(kStoryHashes) ? -1 : static_cast<int>(found - std::begin(kStoryHashes));
}

// The same quest logic with more or fewer changes, empty if anything is wrong.
std::vector<uint8_t> storyWith(std::vector<uint8_t> story, int level, int wanted) {
    for (; level < wanted && !story.empty(); ++level) story = changedStory(story, kStoryUp[level], kStoryHashes[level + 1]);
    for (; level > wanted && !story.empty(); --level) story = changedStory(story, kStoryDown[level - 1], kStoryHashes[level - 1]);
    return story;
}

// Puts the quest fixes in or takes them out. False if a file cannot be written; an unknown version, for example of a mod, stays as it is.
bool setQuests(const fs::path &folder, Quests wanted) {
    const fs::path story = folder / kStory, saved = folder / kOldStory;
    std::error_code error;
    std::vector<uint8_t> now;
    const bool there = fs::exists(story, error);
    if (there && !readAll(story, now)) return false;
    const bool earlier = hashOf(now) == kEarlierStoryHash;
    if (earlier) {
        // From here on as if this setup had made it. The saved file of GOG stays as it is; if it is missing, removing works it out.
        now = changedStory(now, IDR_QUESTS_UPDATE, kStoryHashes[kPatched]);
        if (now.empty()) return false;
    }
    const int level = questsIn(now);
    if (wanted == kPlain) {
        if (level > kPlain || !there) {
            // The saved file may be gone or damaged. Then the old one is worked out from the present one.
            std::vector<uint8_t> old = read(saved);
            if (questsIn(old) != kPlain) old = there ? storyWith(now, level, kPlain) : std::vector<uint8_t>{};
            if (old.empty() ? there : !write(story, old.data(), old.size())) return false;
        }
        fs::remove(saved, error);
        return !error;
    }
    if (level < 0 || (level == wanted && !earlier)) return true;
    const std::vector<uint8_t> change = storyWith(now, level, wanted);
    if (change.empty()) return false;
    if (level == kPlain) {
        std::vector<uint8_t> copy;
        if (!write(saved, now.data(), now.size()) || !readAll(saved, copy) || copy != now) return false;
    }
    return write(story, change.data(), change.size());
}

// Size of the picture of the game, the same calculation as viewSize() in the renderer.
SIZE pictureSize(const fs::path &settings) {
    const auto number = [&](const wchar_t *key, int usual) { return static_cast<int>(GetPrivateProfileIntW(L"display", key, usual, settings.c_str())); };
    int height = number(L"view_height", 768), width = number(L"window_width", 0), across = number(L"window_height", 0);
    if (height < 400 || height > 2400) height = 768;
    if (width <= 0 || across <= 0) {
        width = GetSystemMetrics(SM_CXSCREEN);
        across = GetSystemMetrics(SM_CYSCREEN);
    }
    return {(MulDiv(height, width, across) + 7) & ~7, height};
}

bool createShortcut(const fs::path &program) {
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&link)))) return false;
    link->SetPath(program.c_str());
    link->SetWorkingDirectory(program.parent_path().c_str());
    return SUCCEEDED(link.As(&file)) && SUCCEEDED(file->Save((known(FOLDERID_Desktop) / L"Divine Divinity HD.lnk").c_str(), TRUE));
}

std::wstring notWritten(const fs::path &file) {
    return tr(L"There is a problem with this file. Is the game running, or the disk full? Then try again.\n", L"Mit dieser Datei gibt es ein Problem. Läuft das Spiel noch, oder ist der Datenträger voll? Danach noch einmal versuchen.\n") + file.wstring();
}

} // namespace

bool german() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN; }

fs::path findGame() {
    HKEY games;
    fs::path found;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\GOG.com\\Games", 0, KEY_READ | KEY_WOW64_32KEY, &games)) return found;
    wchar_t name[256];
    for (DWORD i = 0; found.empty() && !RegEnumKeyW(games, i, name, 256); ++i) {
        wchar_t path[MAX_PATH];
        DWORD size = sizeof path;
        if (RegGetValueW(games, name, L"path", RRF_RT_REG_SZ, nullptr, path, &size)) continue;
        if (checkGame(path) == GameState::kGood) found = path;
    }
    RegCloseKey(games);
    return found;
}

fs::path usualTarget() { return known(FOLDERID_Profile) / L"Games" / L"Divine Divinity HD"; }

bool isOurs(const fs::path &folder) {
    std::error_code error;
    return !fs::exists(folder / kUnfinished, error) && fs::exists(folder / kOriginal, error) && fs::exists(folder / kSettings, error);
}

bool isInstalled(const fs::path &folder) {
    std::error_code error;
    return fs::is_directory(folder / kBackup, error);
}

bool wantsQuests(const fs::path &folder) { return GetPrivateProfileIntW(L"setup", L"quest_fixes", 1, (folder / kSettings).c_str()) != 0; }
bool wantsRepairs(const fs::path &folder) { return GetPrivateProfileIntW(L"setup", L"quest_repairs", 1, (folder / kSettings).c_str()) != 0; }

bool knownQuests(const fs::path &folder) {
    const std::vector<uint8_t> story = read(folder / kStory);
    return questsIn(story) >= 0 || hashOf(story) == kEarlierStoryHash;
}

GameState checkGame(const fs::path &folder) {
    const std::vector<uint8_t> program = read(folder / L"div.exe");
    if (program.empty()) return GameState::kMissing;
    return checkProgram(program) && !originalRenderer(folder).empty() ? GameState::kGood : GameState::kUnknownVersion;
}

std::wstring problem(const Request &r) {
    std::error_code error;
    const bool update = isOurs(r.target), direct = !r.copy && !r.target.empty() && sameFolder(r.game, r.target);
    if (direct && fs::exists(r.target / kUnfinished, error))
        return tr(L"This is a copy that is not finished. Go on with it under More options.", L"Das ist eine unfertige Kopie. Unter Mehr Optionen geht es damit weiter.");
    if (direct && read(r.target / L"config.div").empty() && checkGame(r.game) != GameState::kMissing)
        return tr(L"The file config.div of the game is missing. Repair the game with GOG first.", L"Die Datei config.div des Spiels fehlt. Repariere das Spiel zuerst mit GOG.");
    if (direct && !update) {
        const GameState state = checkGame(r.game);
        if (state == GameState::kMissing) return tr(L"There is no div.exe in the folder of the game.", L"Im Ordner des Spiels gibt es keine div.exe.");
        // Without a backup nothing changed may be taken for the original.
        if (state == GameState::kUnknownVersion || (!isInstalled(r.game) && hashOf(read(r.game / L"slash4.dll")) != kRendererHash))
            return tr(L"This is not the unchanged version 1.0.0.62 of GOG. Other versions do not work.", L"Das ist nicht die unveränderte Version 1.0.0.62 von GOG. Andere Versionen funktionieren nicht.");
    }
    if (r.target.empty() || !r.target.is_absolute()) return r.game.empty() ? tr(L"Choose the folder of the installed game.", L"Wähle den Ordner des installierten Spiels.")
                                                                          : tr(L"Choose a folder for the copy.", L"Wähle einen Ordner für die Kopie.");
    if (!plainPath(r.target) || !plainPath(r.packs))
        return tr(L"A folder has characters in its name that the old game does not know.", L"Ein Ordnername enthält Zeichen, die das alte Spiel nicht kennt.");
    if (update) {
        if (checkGame(r.target) != GameState::kGood) return tr(L"The game in this folder is damaged or has another version.", L"Das Spiel in diesem Ordner ist beschädigt oder hat eine andere Version.");
    } else if (!direct) {
        if (r.game.empty()) return tr(L"Choose the folder of the installed game.", L"Wähle den Ordner des installierten Spiels.");
        if (isOurs(r.game) || isInstalled(r.game) || fs::exists(r.game / kUnfinished, error)) return tr(L"This game already has our renderer. A copy needs the game as GOG installed it.", L"Dieses Spiel hat unseren Renderer schon. Für eine Kopie muss es so sein, wie GOG es installiert hat.");
        const GameState state = checkGame(r.game);
        if (state == GameState::kMissing) return tr(L"There is no div.exe in the folder of the game.", L"Im Ordner des Spiels gibt es keine div.exe.");
        if (state == GameState::kUnknownVersion)
            return tr(L"This is not the unchanged version 1.0.0.62 of GOG. Other versions do not work.", L"Das ist nicht die unveränderte Version 1.0.0.62 von GOG. Andere Versionen funktionieren nicht.");
        if (contains(r.game, r.target) || contains(r.target, r.game))
            return tr(L"The copy needs a folder of its own, outside of the installed game.", L"Die Kopie braucht einen eigenen Ordner außerhalb des installierten Spiels.");
        const bool unfinished = fs::exists(r.target / kUnfinished, error);
        if (!unfinished && fs::exists(r.target, error) && !(fs::is_directory(r.target, error) && fs::is_empty(r.target, error)))
            return tr(L"The folder for the copy is not empty.", L"Der Ordner für die Kopie ist nicht leer.");
    }
    if (!r.packs.empty() && !(r.packs.is_absolute() && fs::exists(r.packs / L"floor.ddhd", error)))
        return tr(L"There are no HD packs in this folder (floor.ddhd is missing). Leave it empty to play without them.",
                  L"In diesem Ordner sind keine HD-Pakete (floor.ddhd fehlt). Ohne Pakete einfach leer lassen.");
    return {};
}

std::wstring install(const Request &r) {
    if (const std::wstring wrong = problem(r); !wrong.empty()) return wrong;
    const bool update = isOurs(r.target), direct = !r.copy && sameFolder(r.game, r.target);
    if (update || direct)
        if (const std::wstring wrong = locked(r.target); !wrong.empty()) return wrong;
    if (direct && !update && !backUp(r.target)) return notWritten(r.target / kBackup);
    if (!update && !direct)
        if (const std::wstring wrong = copyGame(r.game, r.target, r.quiet); !wrong.empty()) return wrong;
    const fs::path settings = r.target / kSettings;

    // Our renderer takes the place of the original one, which it needs under its new name.
    const std::vector<uint8_t> original = originalRenderer(r.target);
    if (original.empty()) return notWritten(r.target / L"slash4.dll");
    if (!write(r.target / kOriginal, original.data(), original.size())) return notWritten(r.target / kOriginal);
    const HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_RENDERER), RT_RCDATA);
    const HGLOBAL loaded = resource ? LoadResource(nullptr, resource) : nullptr;
    if (!loaded || !write(r.target / L"slash4.dll", LockResource(loaded), SizeofResource(nullptr, resource))) return notWritten(r.target / L"slash4.dll");

    std::vector<uint8_t> program = read(r.target / L"div.exe");
    uint8_t *flag = addressFlag(program);
    if (!flag) return notWritten(r.target / L"div.exe");
    if (!(*flag & kLargeAddresses)) {
        *flag |= kLargeAddresses;
        if (!write(r.target / L"div.exe", program.data(), program.size())) return notWritten(r.target / L"div.exe");
    }

    // The game reads its size before it loads the renderer.
    const SIZE size = pictureSize(settings);
    const int width = size.cx, height = size.cy;
    const std::vector<uint8_t> before = read(r.target / L"config.div");
    std::string config(before.begin(), before.end());
    setNumber(config, "width ", width);
    setNumber(config, "height ", height);
    const int32_t plugin = 3, none = 0;     // counted from 0: slash4.dll
    const uint8_t ended[] = {1, 0, 0, 0, 2, 0, 0, 0};   // the last run ended well, else the game asks
    const int32_t values[] = {3, 0, -1, width, height, 1, 0x3f800000, 0, 4, 1, 0, 1, 0};   // the sixth: full screen
    if (config.empty() || !write(r.target / L"config.div", config.data(), config.size()) || !write(r.target / L"slashed.cfg", &plugin, 4) ||
        !write(r.target / L"slashed-software.cfg", values, sizeof values) || !write(r.target / L"init.cfg", &none, 4) || !write(r.target / L"sinfo.000", ended, sizeof ended))
        return notWritten(r.target / L"config.div");

    // Everything that is not in this file has its usual value.
    if (!update && !write(settings, "[display]\r\n", 11)) return notWritten(settings);
    if (!r.packs.empty() && !WritePrivateProfileStringW(L"display", L"hd_path", r.packs.c_str(), settings.c_str())) return notWritten(settings);
    if (!WritePrivateProfileStringW(L"setup", L"quest_fixes", r.quests ? L"1" : L"0", settings.c_str())) return notWritten(settings);
    // Without the fixes there is nothing to repair, so the last choice stays.
    if (r.quests && !WritePrivateProfileStringW(L"setup", L"quest_repairs", r.repairs ? L"1" : L"0", settings.c_str())) return notWritten(settings);
    // Left behind, the next run would copy the game again, over the saved games.
    std::error_code error;
    fs::remove(r.target / kUnfinished, error);
    if (error) return notWritten(r.target / kUnfinished);
    if (!setQuests(r.target, !r.quests ? kPlain : r.repairs ? kRepaired : kPatched)) return notWritten(r.target / kStory);
    if (r.shortcut && !createShortcut(r.target / L"div.exe")) return tr(L"All done, only the shortcut could not be created.", L"Alles fertig, nur die Verknüpfung ließ sich nicht anlegen.");
    return {};
}

std::wstring removeFrom(const fs::path &game) {
    if (!game.is_absolute() || !isInstalled(game)) return tr(L"The renderer is not installed in this game.", L"In diesem Spiel ist der Renderer nicht installiert.");
    if (const std::wstring wrong = locked(game); !wrong.empty()) return wrong;
    const fs::path backup = game / kBackup;
    std::error_code error;

    // GOG may have updated the game since. Then its new files stay.
    const std::vector<uint8_t> current = read(game / L"slash4.dll");
    if (current.empty() || isOurRenderer(current)) {
        const std::vector<uint8_t> renderer = originalRenderer(game);
        if (renderer.empty() || !write(game / L"slash4.dll", renderer.data(), renderer.size())) return notWritten(game / L"slash4.dll");
    }
    if (checkProgram(read(game / L"div.exe")) || !fs::exists(game / L"div.exe", error)) {
        // Exactly the old file if it is there, else the same without our change.
        std::vector<uint8_t> program = read(backup / L"div.exe");
        if (!checkProgram(program)) program = originalProgram(game);
        if (program.empty() || !write(game / L"div.exe", program.data(), program.size())) return notWritten(game / L"div.exe");
    }

    // Other settings in this file may be newer than the backup, so only the size of the picture goes back.
    std::vector<uint8_t> old, now;
    if (!readAll(backup / L"config.div", old) && fs::exists(backup / L"config.div", error)) return notWritten(backup / L"config.div");
    if (fs::exists(game / L"config.div", error) && !readAll(game / L"config.div", now)) return notWritten(game / L"config.div");
    const std::string before(old.begin(), old.end());
    std::string config = now.empty() ? before : std::string(now.begin(), now.end());
    for (const char *key : {"width ", "height "})
        if (const int value = numberOf(before, key)) setNumber(config, key, value);
    if (!config.empty() && !write(game / L"config.div", config.data(), config.size())) return notWritten(game / L"config.div");
    for (const wchar_t *name : {L"slashed.cfg", L"slashed-software.cfg", L"init.cfg"}) {
        if (readAll(backup / name, old)) {
            if (!write(game / name, old.data(), old.size())) return notWritten(game / name);
        } else if (fs::exists(backup / (std::wstring(name) + kAbsent), error)) {
            fs::remove(game / name, error);     // it was not there before
        } else if (fs::exists(backup / name, error)) {
            return notWritten(backup / name);   // there, but it cannot be read at the moment
        }
    }

    if (!setQuests(game, kPlain)) return notWritten(game / kStory);
    for (const wchar_t *name : {kOriginal, L"slash_copy_world.dll", L"slash_copy_white.dll", L"dd_renderer.log", kSettings}) {
        fs::remove(game / name, error);
        if (error) return notWritten(game / name);
    }
    // Until here everything can be done again. The backup loses its name in one step, so there is never half of one.
    fs::path done = game / (std::wstring(kBackup) + L".old");
    dropBackup(done);
    // Something of others may lie in there. Then it stays.
    for (int i = 2; fs::exists(done, error); ++i) done = game / (std::wstring(kBackup) + L".old" + std::to_wstring(i));
    fs::rename(backup, done, error);
    if (error) return notWritten(backup);
    dropBackup(done);
    return {};
}
