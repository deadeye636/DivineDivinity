#include "saved_pictures.h"
#include "main_menu.h"
#include "patch.h"
#include "pictures.h"
#include "settings.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <new>
#include <string>

namespace {

// Addresses in div.exe 1.0.0.62, see docs/original-engine.md.
constexpr uintptr_t kLoadingCall = 0x4acc6e, kReadTga = 0x504950;   // cdecl (pixels, width, height, file), 24 bits, blue first, from the top
constexpr uintptr_t kInfoCall = 0x51e4bb, kOpenFile = 0x5e5cb8;     // cdecl fopen("savegames\name\quickinfo.000", "rb")
constexpr uintptr_t kSmallCall = 0x51e51b, kMakeSprite = 0x5587f0;  // cdecl (pixels, width, height, 0), copies the pixels
constexpr uintptr_t kAllocate = 0x4fa4b0;                           // cdecl (bytes, source file, line)
constexpr uintptr_t kScreenWidth = 0x64d9b8, kScreenHeight = 0x64d9bc;
constexpr int kLargestSmall = 1024;         // columns and rows, the game has 158 and 118. More comes from a broken file
const std::string kPicture = "shot.xxx";

std::string g_picture;                      // of the game chosen in the list

// The middle of a picture in the shape of `width` times `height`, scaled to this size. Catmull-Rom, which gets wider when the picture shrinks.
Pixels fitted(const Pixels &from, int width, int height) {
    const double scale = std::max(double(width) / from.width, double(height) / from.height), wider = std::max(1 / scale, 1.0);
    struct Tap { int from; float weight; };
    auto tapsAt = [&](int place, int size, int fromSize) {
        const double middle = (place + 0.5 - size / 2.0) / scale + fromSize / 2.0 - 0.5;
        std::vector<Tap> taps;
        float sum = 0;
        for (int i = int(std::ceil(middle - 2 * wider)); i <= middle + 2 * wider; ++i) {
            const double t = std::abs(i - middle) / wider;
            const float weight = float(t < 1 ? (1.5 * t - 2.5) * t * t + 1 : ((2.5 - 0.5 * t) * t - 4) * t + 2);
            taps.push_back({std::clamp(i, 0, fromSize - 1), weight});
            sum += weight;
        }
        for (Tap &t : taps) t.weight /= sum;
        return taps;
    };
    // First across, then down.
    std::vector<Colour> across(size_t(width) * from.height);
    for (int x = 0; x < width; ++x) {
        const std::vector<Tap> taps = tapsAt(x, width, from.width);
        for (int y = 0; y < from.height; ++y) {
            Colour &sum = across[size_t(y) * width + x];
            for (const Tap &t : taps) {
                const Colour c = colourOf(from.at(t.from, y));
                sum = {sum.r + c.r * t.weight, sum.g + c.g * t.weight, sum.b + c.b * t.weight};
            }
        }
    }
    Pixels to;
    to.width = width;
    to.height = height;
    to.data.resize(size_t(width) * height);
    auto byte = [](float value) { return uint32_t(std::clamp(value, 0.f, 255.f)); };
    for (int y = 0; y < height; ++y) {
        const std::vector<Tap> taps = tapsAt(y, height, from.height);
        for (int x = 0; x < width; ++x) {
            Colour sum{4, 2, 4};            // half a step, because the game cuts off what does not fit into 16 bits
            for (const Tap &t : taps) {
                const Colour &c = across[size_t(t.from) * width + x];
                sum = {sum.r + c.r * t.weight, sum.g + c.g * t.weight, sum.b + c.b * t.weight};
            }
            to.data[size_t(y) * width + x] = byte(sum.r) | byte(sum.g) << 8 | byte(sum.b) << 16;
        }
    }
    return to;
}

// Gives the game a picture as large as the screen, which it then shows as it is. The pictures of the menu stay, `main_menu.cpp` enlarges them.
bool readFitted(uint8_t **pixels, int *width, int *height, const std::string &file) {
    if (file.size() < kPicture.size() || file.compare(file.size() - kPicture.size(), kPicture.size(), kPicture)) return false;
    const int wide = *reinterpret_cast<const int *>(kScreenWidth), high = *reinterpret_cast<const int *>(kScreenHeight);
    Pixels picture;
    if (!readTga(file, &picture) || (picture.width == wide && picture.height == high) || isMenuPicture(picture)) return false;
    picture = fitted(picture, wide, high);
    auto *to = static_cast<uint8_t *>(reinterpret_cast<void *(__cdecl *)(size_t, const char *, int)>(kAllocate)(picture.data.size() * 3, "saved_pictures.cpp", __LINE__));
    if (!to) return false;
    *pixels = to;
    *width = wide;
    *height = high;
    for (const uint32_t p : picture.data) {
        *to++ = uint8_t(p >> 16);
        *to++ = uint8_t(p >> 8);
        *to++ = uint8_t(p);
    }
    return true;
}

void __cdecl readLoadingPicture(uint8_t **pixels, int *width, int *height, const char *file) {
    try {
        if (file && readFitted(pixels, width, height, file)) return;
    } catch (const std::bad_alloc &) {
    }
    reinterpret_cast<void(__cdecl *)(uint8_t **, int *, int *, const char *)>(kReadTga)(pixels, width, height, file);
}

void *__cdecl openInfo(const char *path, const char *mode) {
    g_picture = path;
    g_picture.replace(g_picture.rfind('\\') + 1, std::string::npos, kPicture);
    return reinterpret_cast<void *(__cdecl *)(const char *, const char *)>(kOpenFile)(path, mode);
}

// The small picture of the game holds the whole screen, squeezed to 4:3.
void *__cdecl makeSmallPicture(const uint16_t *pixels, int width, int height, int zero) {
    std::vector<uint16_t> better;
    try {
        Pixels picture;
        if (width > 0 && height > 0 && width <= kLargestSmall && height <= kLargestSmall && readTga(g_picture, &picture))
            for (const uint32_t p : fitted(picture, width, height).data)
                better.push_back(uint16_t(std::max(1u, (p >> 3 & 31) << 11 | (p >> 10 & 63) << 5 | (p >> 19 & 31))));     // 0 would be a hole
    } catch (const std::bad_alloc &) {
        better.clear();
    }
    return reinterpret_cast<void *(__cdecl *)(const uint16_t *, int, int, int)>(kMakeSprite)(better.empty() ? pixels : better.data(), width, height, zero);
}

} // namespace

void startSavedPictures() {
    if (callMatches(kLoadingCall, kReadTga) && callMatches(kInfoCall, kOpenFile) && callMatches(kSmallCall, kMakeSprite)) {
        redirectCall(kLoadingCall, kReadTga, reinterpret_cast<void *>(&readLoadingPicture));
        redirectCall(kInfoCall, kOpenFile, reinterpret_cast<void *>(&openInfo));
        redirectCall(kSmallCall, kMakeSprite, reinterpret_cast<void *>(&makeSmallPicture));
    } else {
        logLine("pictures of saved games as in the original, unknown game version");
    }
}
