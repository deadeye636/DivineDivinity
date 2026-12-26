#include "flames.h"
#include "hd_world.h"
#include "patch.h"
#include "settings.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace {

// Addresses in div.exe 1.0.0.62, see docs/original-engine.md.
constexpr uintptr_t kAdvanceAll = 0x582cc0;         // moves the animations of all objects of the world on, once per tick
constexpr uintptr_t kAdvanceCalls[] = {0x4a735b, 0x5a5a23};
constexpr uintptr_t kOtherLoopCall = 0x4aa9fc, kAdvanceAll2 = 0x49c440;  // a second main loop gets there in two steps
constexpr uintptr_t kPictureCount = 0x44d920;       // number of pictures of an animation
constexpr uintptr_t kLoopCall = 0x582f25;           // asks for it, right before the picture becomes (edi + 1) % number
constexpr uintptr_t kWorld = 0x658bdc;              // objects at +0x20, their number at +0x28, catalogue at +0x1c
constexpr int kObjectSize = 0x6c, kEntrySize = 0x94;
constexpr uint32_t kLight = 0x800, kTwinkles = 0x200;

bool g_available = false;
uint32_t g_tick = 0;

template <class T> T at(uintptr_t address) { return *reinterpret_cast<const T *>(address); }

// Lights that are no glittering items, and some fires that have no light of their own.
bool isFlame(uintptr_t object) {
    const uintptr_t world = at<uint32_t>(kWorld), first = at<uint32_t>(world + 0x20);
    if (object < first || object >= first + at<uint32_t>(world + 0x28) * kObjectSize) return false;  // not of this world
    const int animation = at<int>(object + 0x48);
    if (animation == 50 || animation == 101 || animation == 103 || animation == 104) return true;
    if (!(at<uint32_t>(object + 0x30) & kLight)) return false;
    const uintptr_t entry = at<uint32_t>(world + 0x1c) + at<uint32_t>(object + 0x24) * kEntrySize;
    return !(at<uint32_t>(entry + 0x1c) & kTwinkles);
}

Shines lightOf(uintptr_t object) {
    if (!isFlame(object)) return Shines::kNot;
    switch (at<int>(object + 0x48)) {   // animation
    case 0: case 1: case 16: case 17: case 48: case 49: return Shines::kTorch;
    case 15: case 28: case 29: case 47: case 50: case 100: case 101: case 102: case 103: case 104: case 171: case 222: case 245: case 246:
        return Shines::kFire;
    default: return Shines::kSteady;
    }
}

int __cdecl holdsPicture(uintptr_t object) {
    if (!g_available || !effectsEnabled() || !hdEnabled() || g_settings.flameSpeed >= 1 || !isFlame(object)) return 0;
    const double speed = g_settings.flameSpeed;
    return std::floor(g_tick * speed) == std::floor((g_tick + 1) * speed);
}

__declspec(naked) void countTick() {
    __asm {
        inc g_tick
        push kAdvanceAll
        ret
    }
}

__declspec(naked) void countOtherTick() {
    __asm {
        inc g_tick
        push kAdvanceAll2
        ret
    }
}

// Two arguments on the stack, object in esi, its picture in edi. One less there keeps the picture as it is.
__declspec(naked) void onLoop() {
    __asm {
        push dword ptr [esp + 8]
        push dword ptr [esp + 8]
        mov eax, kPictureCount
        call eax
        push eax
        push esi
        call holdsPicture
        add esp, 4
        sub edi, eax
        pop eax
        ret 8
    }
}

} // namespace

void startFlames() {
    if (g_available) return;
    bool known = callMatches(kLoopCall, kPictureCount) && callMatches(kOtherLoopCall, kAdvanceAll2);
    for (const uintptr_t site : kAdvanceCalls) known = known && callMatches(site, kAdvanceAll);
    if (known) {
        known = redirectCall(kLoopCall, kPictureCount, reinterpret_cast<void *>(&onLoop)) &&
                redirectCall(kOtherLoopCall, kAdvanceAll2, reinterpret_cast<void *>(&countOtherTick));
        for (const uintptr_t site : kAdvanceCalls) known = known && redirectCall(site, kAdvanceAll, reinterpret_cast<void *>(&countTick));
        g_available = known;
    }
    logLine(g_available ? "speed of flames adjustable" : "speed of flames as in the original, unknown game version");
}

bool flamesAvailable() { return g_available; }
unsigned gameTicks() { return g_tick; }

void collectObjects(std::unordered_map<uint32_t, Shines> *images) {
    images->clear();
    if (!g_available) return;
    const uintptr_t world = at<uint32_t>(kWorld), first = at<uint32_t>(world + 0x20);
    const uintptr_t end = first + uintptr_t(at<uint32_t>(world + 0x28)) * kObjectSize;
    for (uintptr_t object = first; object < end; object += kObjectSize) {
        const uintptr_t sprite = at<uint32_t>(object + 0x68);
        if (!sprite || !at<uint32_t>(sprite + 4)) continue;     // the game clears it before it draws
        const uint32_t changed = at<uint32_t>(sprite + 0x24);   // copy with an effect, for example under the mouse
        Shines &light = (*images)[changed ? changed : at<uint32_t>(object + 0x60)];
        light = std::max(light, lightOf(object));
    }
}

double flameSpeed() { return g_settings.flameSpeed; }

void setFlameSpeed(double speed) {
    speed = std::clamp(std::round(speed * 20) / 20, 0.25, 1.0);
    if (speed == g_settings.flameSpeed) return;
    g_settings.flameSpeed = speed;
    saveSetting("flame_speed", static_cast<int>(std::lround(speed * 100)));
}
