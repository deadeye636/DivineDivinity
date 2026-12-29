// Calls the light calculation of the original renderer directly, before and after the correction of src/dusk_light.cpp, without the game.
// Prints the red value (0 to 63) of a place at three distances from a lamp, for ambient light from full (day) to none (night).
// Build and run: test/check_dusk_light.ps1
#include "../src/dusk_light.h"
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

void logLine(const char *format, ...) {
    va_list a;
    va_start(a, format);
    vprintf(format, a);
    va_end(a);
    puts("");
}

struct Lamp { uint32_t offset; int inner, outer, slope; };    // function, and where its light keeps the radius
constexpr Lamp kLamps[] = {{0x10930, 0x34, 0x30, 0x40}, {0x13590, 0x40, 0x3c, 0x4c}};

int light(HMODULE renderer, const Lamp &lamp, int distance, int kind, float ambient, float base, float full) {
    static uint8_t object[0x120], data[0x100];
    memset(object, 0, sizeof object);
    memset(data, 0, sizeof data);
    auto put = [](uint8_t *to, int offset, auto value) { memcpy(to + offset, &value, 4); };
    put(object, 8, 1);
    put(object, 0x110, static_cast<void *>(data));
    for (int i : {0xc, 0x10, 0x14}) put(data, i, 1.f);
    put(data, 0x2c, -1);
    put(data, lamp.inner, 50);
    put(data, lamp.outer, 200);
    put(data, lamp.slope, -1.f / 150);
    int place[] = {distance, 0, 0};
    const short start = short((base + ambient * full) * 63 + 0.5f);
    short colour[4] = {start, start, start, 0};
    using Fn = int(__fastcall *)(void *, void *, int *, int, short *, int, float, float, float, float, float);
    reinterpret_cast<Fn>(reinterpret_cast<uintptr_t>(renderer) + lamp.offset)(object, nullptr, place, 0, colour, kind, base, full, ambient * full, ambient * full, ambient * full);
    return colour[2];
}

// With one unexpected byte at the second place, the first one has to stay as it is, too.
bool unknownStays(HMODULE renderer) {
    auto *first = reinterpret_cast<uint8_t *>(renderer) + 0x10b00, *second = reinterpret_cast<uint8_t *>(renderer) + 0x13809;
    DWORD old;
    VirtualProtect(second, 1, PAGE_EXECUTE_READWRITE, &old);
    second[12] ^= 1;
    uint8_t before[2][13], after[2][13];
    memcpy(before[0], first, 13), memcpy(before[1], second, 13);
    correctDuskLight(renderer);
    memcpy(after[0], first, 13), memcpy(after[1], second, 13);
    second[12] ^= 1;
    return !memcmp(before, after, sizeof before);
}

int main(int, char **argv) {
    const HMODULE renderer = LoadLibraryExA(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!renderer) return puts("no renderer"), 2;
    int bad = 0, untouched[2][12][2];       // day and night of the original, before and after
    if (!unknownStays(renderer)) puts("changed an unknown renderer"), ++bad;
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) correctDuskLight(renderer);
        puts(pass ? "corrected" : "original");
        int row = 0;
        for (const float full : {0.5f, 0.75f}) {
            for (const Lamp &lamp : kLamps)
                for (int distance : {0, 100, 160}) {
                    printf("  %x strength %.2f distance %3d:", lamp.offset, full, distance);
                    int last = 0, before = 63;
                    bool even = true;       // the light never comes back up while the ambient light goes down
                    for (int step = 10; step >= 0; --step, before = last) {
                        printf(" %2d", last = light(renderer, lamp, distance, 1, step / 10.f, 1 - full, full));
                        even = even && last <= before;
                    }
                    const int night = light(renderer, lamp, distance, 2, 0, 1 - full, full), day = light(renderer, lamp, distance, 1, 1, 1 - full, full);
                    int *own = untouched[pass][row++];
                    own[0] = light(renderer, lamp, distance, 0, 1, 1 - full, full);
                    own[1] = night;
                    printf(" | night %d\n", night);
                    if (pass && (!even || std::abs(last - night) > 1 || day != 63)) ++bad;
                }
        }
    }
    if (memcmp(untouched[0], untouched[1], sizeof untouched[0])) puts("day or night changed"), ++bad;
    printf("%s\n", bad ? "BAD" : "ok, no step between dusk and night");
    return bad != 0;
}
