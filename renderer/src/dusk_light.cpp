#include "dusk_light.h"
#include "patch.h"
#include "settings.h"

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
