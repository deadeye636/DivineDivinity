#include "map_zoom.h"
#include "patch.h"
#include "settings.h"

#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>

namespace {

// div.exe 1.0.0.62. The level is 2 to 4, for maps 1024, 2048 and 4096 pixels wide. Everything else on the map is calculated
// from the size of the file.
constexpr int kFinest = 4, kMaps = 5;
constexpr uintptr_t kOpensMap = 0x44f900, kOpenCall = 0x44b659;     // thiscall (map, level - 1, for the screen)
constexpr int kInMap = 0x8c;                                        // place of the opened file in the map object
constexpr uintptr_t kWidth = 0x44f93a;                              // operand: width of the finest map
// Operands of the comparisons with the highest level: button, key, state of the button.
constexpr uintptr_t kLimits[] = {0x44bc33, 0x44b812, 0x44b6c3};

bool __fastcall openMap(void *self, void *, int map, int level, int screen) {
    using OpenFn = bool(__thiscall *)(void *, int, int, int);
    const uint32_t usual = 0x1000, width = level >= kFinest ? usual << (level - kFinest + 1) : usual;
    writeCode(kWidth, &width, sizeof width);
    // The place in the middle, in pixels of the world, may lie outside after dragging. The game would calculate with it before it corrects
    // it, and with the large maps that exceeds 32 bits.
    auto *centre = reinterpret_cast<int *>(static_cast<uint8_t *>(self) - kInMap + 0x50);
    centre[0] = std::clamp(centre[0], 0, 0x7fff);
    centre[1] = centre[1] < -0x8000 ? 0xffff : std::clamp(centre[1], 0, 0xffff);    // far below: exceeded already
    const bool opened = reinterpret_cast<OpenFn>(kOpensMap)(self, map, level, screen);
    writeCode(kWidth, &usual, sizeof usual);
    return opened;
}

bool mapsExist(int width) {
    for (int map = 0; map < kMaps; ++map)
        for (const char *ending : {"lzb", "lzi"}) {
            char name[64];
            snprintf(name, sizeof name, "dat\\automap_%d_%04d.%s", map, width, ending);
            if (GetFileAttributesA(besideDll(name).c_str()) == INVALID_FILE_ATTRIBUTES) return false;
        }
    return true;
}

} // namespace

void startMapZoom() {
    int levels = 0;
    while (levels < 2 && mapsExist(0x2000 << levels)) ++levels;
    if (!levels) return;
    bool known = callMatches(kOpenCall, kOpensMap) && *reinterpret_cast<const uint32_t *>(kWidth) == 0x1000;
    for (const uintptr_t limit : kLimits) known = known && *reinterpret_cast<const uint8_t *>(limit) == kFinest;
    if (!known || !redirectCall(kOpenCall, kOpensMap, reinterpret_cast<void *>(&openMap))) {
        logLine("no further zoom levels for the map");
        return;
    }
    const auto highest = static_cast<uint8_t>(kFinest + levels);
    for (const uintptr_t limit : kLimits) writeCode(limit, &highest, 1);
    logLine("%d further zoom levels for the map", levels);
}
