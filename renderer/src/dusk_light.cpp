#include "dusk_light.h"
#include "patch.h"
#include "settings.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

// At night the original adds source * strength to the light of a place, and the strength gets less with the distance. During the dusk it
// adds source * strength * (full strength - ambient), where 1 - ambient / full strength was meant. The full strength is 0.5 or 0.75, so
// without ambient light only this share of the night value is left, and the light jumps when the game goes from dusk to night. At both
// places the full strength is on top of the FPU stack and the strength at this distance in a variable. Dividing the second by the first
// is all it takes. Each copy of the renderer has a full strength of its own.
namespace {

// Offsets in slash4.dll of release 1.0.0.62. Both places read the light source with the same instruction, which these do as well.
constexpr uint32_t kPlaces[] = {0x10b00, 0x13809};
constexpr uint8_t kExpected[2][13] = {{0x8b, 0xb3, 0x10, 0x01, 0, 0, 0xd9, 0x46, 0x0c, 0xd9, 0x44, 0x24, 0x38},
                                      {0x8b, 0xb3, 0x10, 0x01, 0, 0, 0xd9, 0x46, 0x0c, 0xd9, 0x44, 0x24, 0x3c}};

// In div.exe 1.0.0.62. `kLight` works out the light once per picture and hands a time in ticks since midnight to `kLightAt`.
constexpr uintptr_t kLight = 0x50c000, kLightCall = 0x4ab623, kLightAt = 0x597740, kLightAtCall = 0x50c094;
constexpr uintptr_t kDusk = 0x658c24, kStorm = 0x751824, kFirstHour = 0x650f88, kWorld = 0x658c04, kGameSettings = 0x65b3d0;
constexpr uintptr_t kNoDuskCheck = 0x59776c;    // in `kLightAt`: compares `+0x114` of the settings with 0 and jumps to the dusk if it is
constexpr uint8_t kNoDuskCode[] = {0x83, 0xb9, 0x14, 0x01, 0, 0, 0, 0x74, 0x5a};
constexpr int kStormFrom = 17;              // o'clock; the game lets storms darken the light from then on
constexpr int kMostStorm = 1440;            // ticks into an evening of one hour

bool g_available = false;
int g_storm = 0;                            // how dark the storm makes it, up to `kMostStorm`
int g_lastTick = 0;

template <class T> T &at(uintptr_t address) { return *reinterpret_cast<T *>(address); }

// The object with the dusk. Its times are ticks since midnight.
struct Dusk {
    int evening, night, morning, day;
    int eveningSteps, morningSteps;
    int step, kind;
    int unknown;
    float perEveningStep, perMorningStep, perEvening, perMorning;
};
static_assert(offsetof(Dusk, perEveningStep) == 0x24 && offsetof(Dusk, perMorning) == 0x30);

void setTimes(Dusk &dusk, int hour) {
    static const Dusk original = dusk;
    const int length = g_settings.longDusk ? 3 * hour : hour;
    if (dusk.night - dusk.evening == length) return;
    dusk.evening = 24 * hour - length;
    dusk.day = 5 * hour + length;
    dusk.perEvening = dusk.perMorning = 1.0f / length;
    // One step for each colour of the game, or the longer change would be seen as a row of small jumps. The game cuts off what is behind the
    // point, so the share of a step must not be too small.
    static const float share = std::nextafter(1 / 320.f, 1.f);
    dusk.eveningSteps = g_settings.longDusk ? 320 : original.eveningSteps;
    dusk.morningSteps = g_settings.longDusk ? 320 : original.morningSteps;
    dusk.perEveningStep = g_settings.longDusk ? share : original.perEveningStep;
    dusk.perMorningStep = g_settings.longDusk ? share : original.perMorningStep;
}

// The game takes the time for the light from the storm alone, also when it is already darker than that, and checks an hour that lacks the
// first one of the game. So the light stood still during the evening, and jumped when the storm ended. Here the darker one of both counts.
void __fastcall onLight(uintptr_t clock, void *, int anew) {
    Dusk &dusk = *at<Dusk *>(kDusk);
    const int hour = at<int>(clock + 0x10), hourNow = (at<int>(clock + 0xc) + at<int>(kFirstHour)) % 24;
    if (hour <= 0) return reinterpret_cast<void(__thiscall *)(uintptr_t, int)>(kLight)(clock, anew);
    setTimes(dusk, hour);

    const int ticks = at<int>(clock) - g_lastTick, wanted = hourNow >= kStormFrom ? std::min(at<int>(kStorm), kMostStorm) : 0;
    const int most = std::clamp(ticks, 0, 100) * std::max(1, at<int>(at<uint32_t>(kGameSettings) + 0x40));    // the pace at which the game darkens
    g_lastTick = at<int>(clock);
    g_storm = ticks < 0 || ticks > 100 ? wanted : std::clamp(wanted, g_storm - most, g_storm + most);

    int time = (hourNow + 1) * hour - at<int>(clock + 4);
    if (at<int>(at<uint32_t>(kWorld) + 0x4a4) >= 0x8000) time = 0;      // always night underground
    else if (g_storm && time >= dusk.day) time = std::max(time, dusk.evening + int(int64_t(g_storm) * (dusk.night - dusk.evening) / hour));
    reinterpret_cast<void(__thiscall *)(Dusk *, int, int)>(kLightAt)(&dusk, time, anew != 0);
}

// The game leaves out the dusk if a value of its settings is not 0, but never sets that value. It is whatever was in the memory before, so in some
// sessions it was day until midnight and night at once. Without the condition there is always a dusk.
void alwaysDusk() {
    const uint8_t jump = 0xeb;
    if (memcmp(reinterpret_cast<const void *>(kNoDuskCheck), kNoDuskCode, sizeof kNoDuskCode) || !writeCode(kNoDuskCheck + 7, &jump, 1))
        logLine("the game may leave out the dusk, unknown game version");
}

__declspec(naked) void firstPlace() {
    __asm {
        fld dword ptr [esp + 0x3c]      // the variable at 0x38, behind the return address
        fdiv st(0), st(1)
        fstp dword ptr [esp + 0x3c]
        mov esi, [ebx + 0x110]
        ret
    }
}

__declspec(naked) void secondPlace() {
    __asm {
        fld dword ptr [esp + 0x40]
        fdiv st(0), st(1)
        fstp dword ptr [esp + 0x40]
        mov esi, [ebx + 0x110]
        ret
    }
}

}

void startDusk() {
    if (g_available) return;
    g_available = callMatches(kLightAtCall, kLightAt) && redirectCall(kLightCall, kLight, reinterpret_cast<void *>(&onLight));
    if (g_available) alwaysDusk();
    logLine(g_available ? "dusk adjustable" : "dusk as in the original, unknown game version");
}

bool duskAdjustable() { return g_available; }

void correctDuskLight(HMODULE renderer) {
    const auto base = reinterpret_cast<uintptr_t>(renderer);
    for (int i = 0; i < 2; ++i)
        if (memcmp(reinterpret_cast<const void *>(base + kPlaces[i]), kExpected[i], sizeof kExpected[i])) {
            logLine("light of the dusk as in the original, unknown renderer");
            return;
        }
    void (*const targets[])() = {firstPlace, secondPlace};
    for (int i = 0; i < 2; ++i) {
        const uintptr_t place = base + kPlaces[i];
        uint8_t call[6] = {0xe8, 0, 0, 0, 0, 0x90};
        const uint32_t distance = uint32_t(reinterpret_cast<uintptr_t>(targets[i]) - (place + 5));
        memcpy(call + 1, &distance, 4);
        writeCode(place, call, sizeof call);
    }
}
