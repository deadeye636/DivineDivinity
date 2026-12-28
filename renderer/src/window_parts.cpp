#include "window_parts.h"
#include "hd_world.h"
#include "journal.h"
#include "patch.h"
#include "settings.h"

#include <cstring>
#include <new>

namespace {

// div.exe 1.0.0.62: draws a sprite into memory. cdecl (first pixel, sprite, width and height of the area, x, y, pixels
// between two rows). The first two instructions, seven bytes, are replaced by a jump.
constexpr uint32_t kDrawSprite = 0x556a80, kDrawSpriteRest = 0x556a87;
const uint8_t kStart[] = {0x8b, 0x44, 0x24, 0x14, 0x83, 0xec, 0x0c};

struct Call { uint32_t caller, target, sprite; int width, height, x, y, gap; };
std::vector<Call> g_calls;

void __cdecl noteCall(const Call *call) {
    if (!call->x && !call->y && call->width > 0 && call->height > 0) noteJournalBar(call->target, call->sprite);
    if (!hdEnabled() || g_calls.size() >= 8000) return;
    try {
        g_calls.push_back(*call);
    } catch (const std::bad_alloc &) { // this part stays as the original drew it
    }
}

__declspec(naked) void drawSprite() {
    __asm {
        push esp                    // return address and arguments
        call noteCall
        add esp, 4
        mov eax, [esp + 0x14]
        sub esp, 0x0c
        push kDrawSpriteRest
        ret
    }
}

struct Buffer { uint32_t pixels; int pitch, height; };

bool bufferOf(uint32_t image, Buffer *buffer) {
    __try {
        const auto *data = reinterpret_cast<const uint8_t *>(image);
        int16_t size[2];
        uint32_t rows[2];
        memcpy(size, data + 8, 4);
        if (size[0] <= 0 || size[1] < 2) return false;
        // Every row: number of runs, address of the pixels, start and length of the only run, two more bytes.
        memcpy(&rows[0], data + 14, 4);
        memcpy(&rows[1], data + 26, 4);
        *buffer = {rows[0], static_cast<int>(rows[1] - rows[0]) / 2, size[1]};
        return buffer->pitch >= size[0] && buffer->pitch <= 4096;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace

void startWindowParts() {
    if (replaceStart(kDrawSprite, kStart, sizeof kStart, reinterpret_cast<void *>(&drawSprite))) return;
    logLine("windows with a buffer of their own stay without HD");
}

void forgetWindowParts() { g_calls.clear(); }

void windowParts(uint32_t image, std::vector<WindowPart> *parts) {
    Buffer buffer;
    if (g_calls.empty() || !bufferOf(image, &buffer)) return;
    const uint32_t size = uint32_t(buffer.pitch) * buffer.height;
    for (const Call &c : g_calls) {
        if (c.target < buffer.pixels || (c.target - buffer.pixels) / 2 >= size || c.width + c.gap != buffer.pitch) continue;
        const int first = static_cast<int>((c.target - buffer.pixels) / 2), left = first % buffer.pitch, top = first / buffer.pitch;
        parts->push_back({c.sprite, c.caller, left + c.x, top + c.y, {left, top, left + c.width, top + c.height}});
    }
}
