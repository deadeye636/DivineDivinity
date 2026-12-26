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
constexpr int kMostDrops = 200, kIndoors = 4;

bool g_available = false;

int &at(uintptr_t address) { return *reinterpret_cast<int *>(address); }

} // namespace

void startWeather() {
    if (g_available) return;
    g_available = callMatches(kFindCellCall, kFindCell) && callMatches(kSetDropsCall, kSetDrops) && at(kDrawsRain) == 1;
    logLine(g_available ? "rain available" : "rain as in the original, unknown game version");
}

bool rainAvailable() { return g_available; }

double rainAmount() { return g_available ? std::clamp(at(kDrops), 0, kMostDrops) / double(kMostDrops) : 0; }

bool heroIndoors() { return g_available && at(kHeroIndoors) != 0; }

bool isIndoors(int x, int y) {
    using FindCell = const uint8_t *(__thiscall *)(void *, int, int);
    const uint8_t *cell = reinterpret_cast<FindCell>(kFindCell)(reinterpret_cast<void *>(at(kWorldCells)), x, y);
    return cell && (cell[7] & kIndoors);
}

void hideOriginalRain(bool hidden) {
    if (g_available) at(kDrawsRain) = !hidden;
}
