#include "weather.h"
#include "patch.h"
#include "settings.h"

#include <algorithm>
#include <cstdint>

namespace {

// Addresses in div.exe 1.0.0.62, see docs/original-engine.md.
constexpr uintptr_t kDrops = 0x741f20, kDrawsRain = 0x650f48, kHeroIndoors = 0x751828, kWorldCells = 0x75182c;
constexpr uintptr_t kFindCell = 0x59d8f0, kSetDrops = 0x501290;
constexpr uintptr_t kFindCellCall = 0x501336, kSetDropsCall = 0x597adf;
constexpr uintptr_t kTick = 0x5981a0, kTickCall = 0x505e98, kDraw = 0x5982b0, kDrawCall = 0x4a9f29;
constexpr uintptr_t kClock = 0x658c1c, kFirstHour = 0x650f88;
constexpr int kMostDrops = 200, kReflects = 2, kIndoors = 4, kBlackTile = 274;
// In a weather. It rains around a centre that wanders through the world, up to the distance `kLimit`, and most in the middle.
constexpr int kCamera = 4, kCentre = 0xc, kLimit = 0x20, kSwitchedOff = 0x28;

bool g_available = false;
Weather g_forced = kFromGame;

int &at(uintptr_t address) { return *reinterpret_cast<int *>(address); }

const uint8_t *cellAt(int x, int y) {
    using FindCell = const uint8_t *(__thiscall *)(void *, int, int);
    return reinterpret_cast<FindCell>(kFindCell)(reinterpret_cast<void *>(at(kWorldCells)), x, y);
}

using Method = void(__thiscall *)(uintptr_t, int, int);

// The forced weather exists only during the two methods that use it. At any other time the game finds its own values, for example
// when a spell or the story asks for them.
void withForced(uintptr_t method, uintptr_t weathers, int x, int y) {
    const auto original = reinterpret_cast<Method>(method);
    if (g_forced == kFromGame || at(weathers + 4) != 2) return original(weathers, x, y);
    struct { int limit, off, centre[2]; } kept[2];
    for (int i = 0; i < 2; ++i) {   // 0 rain, 1 storm
        const uintptr_t weather = at(at(weathers) + 4 * i);
        kept[i] = {at(weather + kLimit), at(weather + kSwitchedOff), {at(weather + kCentre), at(weather + kCentre + 4)}};
        at(weather + kSwitchedOff) = i != g_forced - kRain;
        at(weather + kLimit) = 8192;
        const int camera[] = {method == kTick ? x : at(weather + kCamera), method == kTick ? y : at(weather + kCamera + 4)};
        for (int k = 0; k < 2; ++k) *reinterpret_cast<float *>(weather + kCentre + 4 * k) = static_cast<float>(camera[k]);
    }
    original(weathers, x, y);
    for (int i = 0; i < 2; ++i) {
        const uintptr_t weather = at(at(weathers) + 4 * i);
        at(weather + kLimit) = kept[i].limit;
        at(weather + kSwitchedOff) = kept[i].off;
        for (int k = 0; k < 2; ++k) at(weather + kCentre + 4 * k) = kept[i].centre[k];
    }
}

void __fastcall onTick(uintptr_t weathers, void *, int x, int y) { withForced(kTick, weathers, x, y); }
void __fastcall onDraw(uintptr_t weathers, void *, int x, int y) { withForced(kDraw, weathers, x, y); }   // lightning

} // namespace

void startWeather() {
    if (g_available) return;
    g_available = callMatches(kFindCellCall, kFindCell) && callMatches(kSetDropsCall, kSetDrops) && at(kDrawsRain) == 1 &&
                  callMatches(kDrawCall, kDraw) &&
                  redirectCall(kTickCall, kTick, reinterpret_cast<void *>(&onTick)) &&
                  redirectCall(kDrawCall, kDraw, reinterpret_cast<void *>(&onDraw));
    logLine(g_available ? "rain available" : "rain as in the original, unknown game version");
}

bool rainAvailable() { return g_available; }

double rainAmount() { return g_available ? std::clamp(at(kDrops), 0, kMostDrops) / double(kMostDrops) : 0; }

bool heroIndoors() { return g_available && at(kHeroIndoors) != 0; }

bool isIndoors(int x, int y) {
    const uint8_t *cell = cellAt(x, y);
    return cell && (cell[7] & kIndoors);
}

double hourOfDay() {
    const uintptr_t clock = g_available ? at(kClock) : 0;
    if (!clock || at(clock + 0x10) <= 0) return -1;
    return (at(clock + 0xc) + at(kFirstHour)) % 24 + std::clamp(1 - double(at(clock + 4)) / at(clock + 0x10), 0.0, 1.0);
}

bool isWater(int x, int y) {
    const uint8_t *cell = g_available ? cellAt(x, y) : nullptr;
    if (!cell || !(cell[7] & kReflects)) return false;
    // The mark also stands for the polished rock in a dream, pictures 224 to 238 of bank 2.
    const int picture = *reinterpret_cast<const int16_t *>(cell);
    return picture > 0 && (picture < 224 || picture > 238);
}

bool isBlack(int x, int y) {
    const uint8_t *cell = g_available ? cellAt(x, y) : nullptr;
    if (!cell) return true;
    const auto *pictures = reinterpret_cast<const int16_t *>(cell);     // of bank 2: the tile and one on top of it, -1 for none
    return (pictures[0] < 0 || pictures[0] == kBlackTile) && pictures[1] < 0;
}

void hideOriginalRain(bool hidden) {
    if (g_available) at(kDrawsRain) = !hidden;
}

Weather forcedWeather() { return g_forced; }
void forceWeather(Weather weather) { g_forced = weather; }
