#include "install.h"
#include "resource.h"

#include <windows.h>
#include <bcrypt.h>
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
constexpr wchar_t kUnfinished[] = L"dd_setup.unfinished";   // lies in the copy until everything is done

std::vector<uint8_t> read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool write(const fs::path &file, const void *data, size_t size) {
    // Files of GOG may be read-only.
    SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_NORMAL);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(static_cast<const char *>(data), static_cast<std::streamsize>(size));
    out.close();
    return !out.fail();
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
    return tr(L"This file cannot be written. Is the game running?\n", L"Diese Datei lässt sich nicht schreiben. Läuft das Spiel noch?\n") + file.wstring();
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

GameState checkGame(const fs::path &folder) {
    std::vector<uint8_t> program = read(folder / L"div.exe");
    uint8_t *flag = addressFlag(program);
    if (!flag) return GameState::kMissing;
    *flag &= ~kLargeAddresses;
    const fs::path renderer = folder / (isOurs(folder) ? kOriginal : L"slash4.dll");
    return hashOf(program) == kGameHash && hashOf(read(renderer)) == kRendererHash ? GameState::kGood : GameState::kUnknownVersion;
}

std::wstring problem(const Request &r) {
    std::error_code error;
    const bool update = isOurs(r.target);
    if (r.target.empty() || !r.target.is_absolute()) return tr(L"Choose a folder for the copy.", L"Wähle einen Ordner für die Kopie.");
    if (!plainPath(r.target) || !plainPath(r.packs))
        return tr(L"A folder has characters in its name that the old game does not know.", L"Ein Ordnername enthält Zeichen, die das alte Spiel nicht kennt.");
    if (update) {
        if (checkGame(r.target) != GameState::kGood) return tr(L"The copy in this folder is damaged. Choose a new folder.", L"Die Kopie in diesem Ordner ist beschädigt. Wähle einen neuen Ordner.");
    } else {
        if (isOurs(r.game) || fs::exists(r.game / kUnfinished, error)) return tr(L"This is already a copy with our renderer. Choose the game as GOG installed it.", L"Das ist schon eine Kopie mit unserem Renderer. Wähle das Spiel, wie GOG es installiert hat.");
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
    const bool update = isOurs(r.target);
    if (!update)
        if (const std::wstring wrong = copyGame(r.game, r.target, r.quiet); !wrong.empty()) return wrong;
    const fs::path settings = r.target / kSettings;

    // Our renderer takes the place of the original one, which it needs under its new name.
    const std::vector<uint8_t> original = read(r.target / (update ? kOriginal : L"slash4.dll"));
    if (hashOf(original) != kRendererHash) return notWritten(r.target / L"slash4.dll");
    if (!update && !write(r.target / kOriginal, original.data(), original.size())) return notWritten(r.target / kOriginal);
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
    // Left behind, the next run would copy the game again, over the saved games.
    std::error_code error;
    fs::remove(r.target / kUnfinished, error);
    if (error) return notWritten(r.target / kUnfinished);
    if (r.shortcut && !createShortcut(r.target / L"div.exe")) return tr(L"All done, only the shortcut could not be created.", L"Alles fertig, nur die Verknüpfung ließ sich nicht anlegen.");
    return {};
}
