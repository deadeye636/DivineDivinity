#include "videos.h"
#include "patch.h"
#include "settings.h"

#include <windows.h>
#include <intrin.h>
#include <new>
#include <vector>

namespace {

// Addresses in div.exe 1.0.0.62, see docs/original-engine.md.
constexpr uintptr_t kCopySlot = 0x6064c8;           // import of BinkCopyToBuffer
constexpr uintptr_t kAfterCopy = 0x499442;          // return address of the call that copies into the picture of the game
constexpr uint32_t kYv12 = 15, kWhole = 0x80000000; // format, and: not only what has changed

struct Bink { uint32_t width, height, frames, frame; };     // the first fields
using CopyFn = int(__stdcall *)(Bink *, void *, int, uint32_t, int, int, uint32_t);
CopyFn g_copy = nullptr;
std::vector<uint8_t> g_pixels;
VideoPicture g_new;
uint32_t g_frame = 0, g_frames = 0;  // number of the last picture, and of all
int g_left = 0;                      // pictures left out

void noteEnd() {
    if (g_frames) logLine("video ended at picture %u of %u, %d left out", g_frame, g_frames, g_left);
    g_frames = g_frame = 0;
    g_left = 0;
}

// The game copies the video into the middle of its picture and does not check whether it fits.
int __stdcall copyVideo(Bink *video, void *to, int pitch, uint32_t height, int x, int y, uint32_t format) {
    if (_ReturnAddress() != reinterpret_cast<void *>(kAfterCopy)) return g_copy(video, to, pitch, height, x, y, format);
    const uint32_t w = video->width, h = video->height;
    bool room = w % 2 == 0 && h % 2 == 0 && w <= 8192 && h <= 8192;
    try {
        if (room) g_pixels.resize(size_t(w) * h * 3 / 2);
    } catch (const std::bad_alloc &) {
        room = false;
    }
    if (g_new.width != int(w) || g_new.height != int(h)) logLine("video %ux%u%s", w, h, room ? "" : " cannot be scaled");
    g_new = {nullptr, int(w), int(h)};
    if (!room) {
        const bool fits = x >= 0 && y >= 0 && (x + int(w)) * 2 <= pitch && y + h <= height;
        return fits ? g_copy(video, to, pitch, height, x, y, format) : 0;
    }
    // 1 means the library has left this picture out to catch up. The game then shows nothing new either.
    const int skipped = g_copy(video, g_pixels.data(), w, h, 0, 0, kYv12 | kWhole);
    if (!skipped) g_new.pixels = g_pixels.data();
    if (video->frame < g_frame) noteEnd();      // a new one follows at once
    g_frame = video->frame;
    g_left += skipped;
    g_frames = video->frames;
    return skipped;
}

} // namespace

void startVideos() {
    const HMODULE bink = GetModuleHandleA("binkw32.dll");
    const FARPROC copy = bink ? GetProcAddress(bink, "_BinkCopyToBuffer@28") : nullptr;
    if (copy && *reinterpret_cast<const FARPROC *>(kCopySlot) == copy) {
        g_copy = reinterpret_cast<CopyFn>(copy);
        if (replaceSlot(kCopySlot, reinterpret_cast<void *>(&copyVideo))) return;
    }
    logLine("videos as in the original, unknown game version");
}

VideoPicture takeVideo() {
    if (!g_new.pixels && g_frames) {
        noteEnd();
        std::vector<uint8_t>().swap(g_pixels);
    }
    const VideoPicture taken = g_new;
    g_new.pixels = nullptr;
    return taken;
}
