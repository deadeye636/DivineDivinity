#include "autosave.h"
#include "game_windows.h"
#include "patch.h"
#include "settings.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {

// Addresses in div.exe 1.0.0.62, see docs/original-engine.md.
constexpr uintptr_t kQuickSaveJump = 0x4ab74b, kQuickSave = 0x4a9fb0;   // once per picture of the world, saves if a number waits at +0x46c
constexpr uintptr_t kNameCall = 0x4aa05b, kPrint = 0x5e5cac;            // sprintf(name, "savegames\quicksave.%d", number)
constexpr uintptr_t kMaySave = 0x4a6e90;                                // thiscall of the object of the game
constexpr uintptr_t kGame = 0x658c04, kTimer = 0x658c44, kIsPaused = 0x505b40, kAgents = 0x658d50;
constexpr int kPlaces = 3;
constexpr ULONGLONG kRoom = 500ull << 20;       // that must be free on the disk, a saved game takes around 20 MB
constexpr DWORD kNextLook = 1000;               // ms
constexpr DWORD kAfterFight = 5000;             // ms, the next enemy may be on the way
constexpr int kNear = 1000;                     // in pixels of the world, a bit more than the view

template <class T> T &at(uintptr_t address) { return *reinterpret_cast<T *>(address); }

bool g_available = false, g_failed = false;
bool g_naming = false;      // the quick save that runs is ours
double g_played = 0;        // ms since the last time, without pauses
int g_ticks = 0;            // of the game with the last picture
DWORD g_time = 0, g_looked = 0, g_fought = 0;

std::string folder(int place) { return besideDll("savegames\\autosave.") + std::to_string(place); }

// When this place was written, 0 if it is empty.
ULONGLONG written(int place) {
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA((folder(place) + "\\quickinfo.000").c_str(), GetFileExInfoStandard, &data)) return 0;
    return ULONGLONG(data.ftLastWriteTime.dwHighDateTime) << 32 | data.ftLastWriteTime.dwLowDateTime;
}

// Without one that has just failed.
int oldestPlace(int failed = 0) {
    int oldest = 0;
    for (int i = 1; i <= kPlaces; ++i)
        if (i != failed && (!oldest || written(i) < written(oldest))) oldest = i;
    return oldest;
}

int __cdecl printName(char *name, const char *format, int number) {
    return sprintf(name, g_naming ? "savegames\\autosave.%d" : format, number);
}

// Someone near by is in a fight.
bool fighting() {
    const uintptr_t agents = at<uint32_t>(kAgents);
    if (!agents || at<int>(agents + 0x10) <= 0) return false;
    const uintptr_t list = at<uint32_t>(agents + 0xc), hero = at<uint32_t>(list);
    if (!hero) return false;
    for (int i = 0; i < at<int>(agents + 0x10); ++i) {
        const uintptr_t agent = at<uint32_t>(list + 4 * i);
        if (!agent || at<uint32_t>(agent + 0x220) & 0x180) continue;    // dead or dying
        if (!at<int>(agent + 0x254)) continue;                          // not fighting
        if (std::abs(at<int>(agent + 4) - at<int>(hero + 4)) < kNear && std::abs(at<int>(agent + 8) - at<int>(hero + 8)) < kNear) return true;
    }
    return false;
}

bool isPaused() { return reinterpret_cast<bool(__thiscall *)(uintptr_t)>(kIsPaused)(at<uint32_t>(kTimer)); }

bool maySave() {
    const uintptr_t game = at<uint32_t>(kGame);
    return !at<int>(game + 0x46c) && !at<int>(game + 0x468) && normalGame() && (g_settings.autosaveInFight || GetTickCount() - g_fought > kAfterFight) &&
           reinterpret_cast<int(__thiscall *)(uintptr_t)>(kMaySave)(game);
}

bool saveIn(int place) {
    const ULONGLONG before = written(place);
    const DWORD start = GetTickCount();
    int &number = at<int>(at<uint32_t>(kGame) + 0x46c);
    number = place;
    g_naming = true;
    reinterpret_cast<void (*)()>(kQuickSave)();
    g_naming = false;
    number = 0;
    const bool saved = written(place) > before;
    logLine("%s automatically in place %d, %lu ms", saved ? "saved" : "could not save", place, GetTickCount() - start);
    return saved;
}

void save() {
    ULARGE_INTEGER room{};
    g_failed = !GetDiskFreeSpaceExA(besideDll("").c_str(), &room, nullptr, nullptr) || room.QuadPart < kRoom;
    if (g_failed) {
        logLine("not saved automatically, less than %llu MB free", kRoom >> 20);
        return;
    }
    CreateDirectoryA(besideDll("savegames").c_str(), nullptr);
    const int place = oldestPlace();
    g_failed = !saveIn(place) && !saveIn(oldestPlace(place));   // a file there may be in use
}

void onQuickSave() {
    reinterpret_cast<void (*)()>(kQuickSave)();
    const DWORD now = GetTickCount(), passed = now - g_time;
    g_time = now;
    const uintptr_t timer = at<uint32_t>(kTimer);
    if (!g_settings.autosave || !timer) {
        g_played = 0;
        return;
    }
    const int ticks = at<int>(timer), step = ticks - g_ticks;
    g_ticks = ticks;
    if (step < 0 || step > 1000) g_played = 0;      // another game was loaded
    if (isPaused()) return;
    g_played += std::min<DWORD>(passed, 250);
    if (now - g_looked < kNextLook) return;
    g_looked = now;
    if (fighting()) g_fought = now;
    if (g_played < g_settings.autosaveMinutes * 60000.0 || !maySave()) return;
    save();
    g_played = 0;
    g_time = GetTickCount();
}

} // namespace

void startAutosave() {
    if (g_available) return;
    g_available = jumpMatches(kQuickSaveJump, kQuickSave) && redirectCall(kNameCall, kPrint, reinterpret_cast<void *>(&printName)) &&
                  redirectJump(kQuickSaveJump, kQuickSave, reinterpret_cast<void *>(&onQuickSave));
    logLine(g_available ? "automatic saving available" : "no automatic saving, unknown game version");
}

bool autosaveAvailable() { return g_available; }
bool autosaveFailed() { return g_failed; }
