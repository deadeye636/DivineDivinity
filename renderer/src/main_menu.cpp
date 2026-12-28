#include "main_menu.h"
#include "hd_images.h"
#include "hd_world.h"
#include "patch.h"
#include "pictures.h"
#include "presenter.h"
#include "resource.h"
#include "settings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <new>

using Microsoft::WRL::ComPtr;

namespace {

// Addresses in div.exe 1.0.0.62, see docs/original-engine.md.
constexpr uintptr_t kFormatCall = 0x47b9ef, kFormat = 0x5e5cac;     // cdecl sprintf(line, "\r%cDivine Divinity-%s", colour, version)
constexpr uintptr_t kDrawCall = 0x47ba35, kDrawText = 0x4f6cc0;     // cdecl (x, y, format, ...), aligned right by the game
constexpr size_t kLineSize = 128;                                   // buffer on the stack of the caller
constexpr uintptr_t kHintCall = 0x4ac866, kDrawHint = 0x4f95b0;     // cdecl (x, y, width, "%s", text) on the loading screen
constexpr uintptr_t kMenu = 0x659f50;                               // +0x34: number of the background in bank 12
// Return addresses: background of the menu, picture of the loading screen, frame and parts of its bar
constexpr uint32_t kDrawsMenu = 0x47b92b, kDrawsLoading = 0x4ac758, kDrawsBar = 0x4ac79e, kDrawsBarPart = 0x4ac818;

// The same picture for the menu and for the loading screen. Only the logo differs in size.
struct Background { int number, width, height; const char *file; };
constexpr int kBank = 12;
constexpr Background kBackgrounds[] = {{1338, 1024, 768, "static\\backe.tga"}, {1337, 800, 600, "static\\back.tga"}, {1336, 640, 480, "static\\backs.tga"}};
constexpr Background kLargest = kBackgrounds[0];
constexpr int kEdge = 4;                    // columns left and right that stay outside, some of them are darker

// What lies behind the logo, four times enlarged, and two masks in the size of the original: red for the logo, green for what lies behind it.
// Made by tools/textures/menu.py.
constexpr RECT kBox{200, 0, 840, 352};      // place in the largest picture
constexpr int kBoxWidth = kBox.right - kBox.left, kBoxHeight = kBox.bottom - kBox.top, kScale = 4;

struct Wide {
    RECT place{};                           // in the picture of the game
    double scene = 1, logo = 1;             // enlargement of both
    double sceneX = 0, logoX = 0, logoY = 0;    // where their first pixel lies in `place`
    std::vector<uint8_t> sprite;            // in the format of the game
    std::vector<uint16_t> colours;
    std::vector<std::shared_ptr<HdImage>> images;
} g_wide;
bool g_available = true;                    // else the menu gets soft borders like all other pages
int g_unused = 0;                           // pictures since it was shown last
constexpr int kIdle = 400;                  // after so many the textures go

int __cdecl formatVersion(char *line, const char *format, int colour, const char *version) {
    const int length = snprintf(line, kLineSize, format, colour, version);
    if (length < 0 || length >= int(kLineSize)) return length;
    const char *missing = packsAvailable() ? "" : g_settings.german ? ", keine HD-Texturen" : ", no HD textures";
    return length + snprintf(line + length, kLineSize - length, " + HD Renderer " RENDERER_VERSION "%s", missing);
}

// The game puts version, hint and bar at the border of its picture. With a smaller or larger interface only the page in the middle is shown.
int hiddenBelow() { return viewSize().cy - shownOfPage().bottom; }

void __cdecl drawVersion(int x, int y, const char *text) {
    reinterpret_cast<void(__cdecl *)(int, int, const char *)>(kDrawText)(x - (viewSize().cx - shownOfPage().right), y - hiddenBelow(), text);
}

void __cdecl drawHint(int x, int y, int width, const char *format, const char *text) {
    reinterpret_cast<void(__cdecl *)(int, int, int, const char *, const char *)>(kDrawHint)(x, y - hiddenBelow(), width, format, text);
}

// --- files ------------------------------------------------------------------------------------------------------

// A picture of the game: 24 bits without compression.
bool readTga(const Background &from, Pixels *to) {
    FILE *f = fopen(besideDll(from.file).c_str(), "rb");
    if (!f) return false;
    uint8_t head[18];
    std::vector<uint8_t> data(size_t(from.width) * from.height * 3);
    const bool whole = fread(head, sizeof head, 1, f) == 1 && head[2] == 2 && head[16] == 24 && (head[12] | head[13] << 8) == from.width &&
                       (head[14] | head[15] << 8) == from.height && !fseek(f, 18 + head[0], SEEK_SET) && fread(data.data(), data.size(), 1, f) == 1;
    fclose(f);
    if (!whole) return false;
    to->width = from.width;
    to->height = from.height;
    to->data.resize(size_t(from.width) * from.height);
    const bool downwards = head[17] & 0x20;
    for (int y = 0; y < from.height; ++y) {
        const uint8_t *in = data.data() + size_t(downwards ? y : from.height - 1 - y) * from.width * 3;
        for (int x = 0; x < from.width; ++x, in += 3) to->data[size_t(y) * from.width + x] = 0xff000000u | in[0] << 16 | in[1] << 8 | in[2];
    }
    return true;
}

bool readResources(Pixels *behind, Pixels *masks) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool read = readResource(IDR_MENU_BEHIND_LOGO, kBoxWidth * kScale, kBoxHeight * kScale, behind) &&
                      readResource(IDR_MENU_MASKS, kBoxWidth, kBoxHeight, masks);
    if (SUCCEEDED(com)) CoUninitialize();
    return read;
}

// --- the picture in the resolution of the game ------------------------------------------------------------------

// Four neighbours and their weights (Catmull-Rom) for a place between two pixels.
struct Taps { int first; float weight[4]; };
Taps tapsAt(double place) {
    const double base = std::floor(place);
    const float t = float(place - base);
    return {int(base) - 1, {((2 - t) * t - 1) * t / 2, ((3 * t - 5) * t * t + 2) / 2, ((4 - 3 * t) * t + 1) * t / 2, (t - 1) * t * t / 2}};
}

// The scene without the logo.
std::vector<Colour> sceneOf(const Pixels &picture, const Pixels &behind, const Pixels &masks) {
    std::vector<Colour> scene(picture.data.size());
    for (size_t i = 0; i < scene.size(); ++i) scene[i] = colourOf(picture.data[i]);
    for (int y = 0; y < kBoxHeight; ++y)
        for (int x = 0; x < kBoxWidth; ++x) {
            const float part = (masks.at(x, y) >> 8 & 255) / 255.f;
            if (part == 0) continue;
            Colour mean;
            for (int j = 0; j < kScale; ++j)
                for (int i = 0; i < kScale; ++i) {
                    const Colour c = colourOf(behind.at(x * kScale + i, y * kScale + j));
                    mean = {mean.r + c.r / 16, mean.g + c.g / 16, mean.b + c.b / 16};
                }
            Colour &to = scene[size_t(y + kBox.top) * picture.width + x + kBox.left];
            to = mixed(to, mean, part);
        }
    return scene;
}

bool compose(Wide &to, const uint8_t *background) {
    Pixels picture, behind, masks;
    if (!readTga(kLargest, &picture) || !readResources(&behind, &masks)) return false;
    const int width = to.place.right - to.place.left, height = to.place.bottom - to.place.top;
    const std::vector<Colour> scene = sceneOf(picture, behind, masks);
    behind = {};
    // First across, then down.
    std::vector<Colour> across(size_t(width) * picture.height);
    for (int x = 0; x < width; ++x) {
        const Taps taps = tapsAt((x + 0.5 - to.sceneX) / to.scene - 0.5);
        for (int y = 0; y < picture.height; ++y) {
            Colour &sum = across[size_t(y) * width + x];
            for (int i = 0; i < 4; ++i) {
                const Colour &c = scene[size_t(y) * picture.width + std::clamp(taps.first + i, 0, picture.width - 1)];
                sum = {sum.r + c.r * taps.weight[i], sum.g + c.g * taps.weight[i], sum.b + c.b * taps.weight[i]};
            }
        }
    }
    to.colours.resize(size_t(width) * height);
    for (int y = 0; y < height; ++y) {
        const Taps taps = tapsAt((y + 0.5) / to.scene - 0.5);
        const double fromY = (y + 0.5 - to.logoY) / to.logo - 0.5;
        for (int x = 0; x < width; ++x) {
            Colour sum;
            for (int i = 0; i < 4; ++i) {
                const Colour &c = across[size_t(std::clamp(taps.first + i, 0, picture.height - 1)) * width + x];
                sum = {sum.r + c.r * taps.weight[i], sum.g + c.g * taps.weight[i], sum.b + c.b * taps.weight[i]};
            }
            const double fromX = (x + 0.5 - to.logoX) / to.logo - 0.5;
            if (const float part = maskAt(masks, 0, fromX, fromY); part > 0) {
                Colour logo;
                const int left = int(std::floor(fromX)), top = int(std::floor(fromY));
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i) {
                        const float weight = float((i ? fromX - left : 1 - fromX + left) * (j ? fromY - top : 1 - fromY + top));
                        const Colour c = colourOf(picture.at(std::clamp<int>(left + i + kBox.left, 0, picture.width - 1), std::clamp<int>(top + j + kBox.top, 0, picture.height - 1)));
                        logo = {logo.r + c.r * weight, logo.g + c.g * weight, logo.b + c.b * weight};
                    }
                sum = mixed(sum, logo, part);
            }
            auto bits = [](float value, int most) { return std::clamp(int(value * most / 255 + 0.5f), 0, most); };
            to.colours[size_t(y) * width + x] = uint16_t(bits(sum.r, 31) << 11 | bits(sum.g, 63) << 5 | bits(sum.b, 31));
        }
    }
    to.sprite = buildSprite(to.colours, width, height, background);
    return true;
}

// Whether an image of the game is one of the pictures. Compares some pixels, the game has fewer steps of colours.
bool shows(const uint8_t *image, const Background &picture) {
    static uint32_t before = 0;             // the answer stays the same while the loading screen draws the same image
    static uint16_t mark = 0;
    static bool answer = false;
    int16_t size[2];
    memcpy(size, image + 8, sizeof size);
    if (size[0] != picture.width || size[1] != picture.height) return false;
    auto pixel = [&](int x, int y) {
        int16_t runs, run[2];
        uint32_t pixels;
        const uint8_t *row = image + 12 + size_t(y) * 12;
        memcpy(&runs, row, 2);
        memcpy(&pixels, row + 2, 4);
        memcpy(run, row + 6, 4);
        return runs == 1 && !run[0] && run[1] == size[0] ? reinterpret_cast<const uint16_t *>(pixels)[x] : uint16_t(0);
    };
    // Every row has to consist of one run, else the next one lies elsewhere.
    for (int y = 0; y < size[1]; ++y) {
        int16_t runs;
        memcpy(&runs, image + 12 + size_t(y) * 12, 2);
        if (runs != 1) return false;
    }
    const uint16_t now = pixel(size[0] / 3, size[1] / 2);
    if (reinterpret_cast<uint32_t>(image) == before && now == mark) return answer;
    before = reinterpret_cast<uint32_t>(image);
    mark = now;
    answer = false;
    Pixels file;
    if (!readTga(picture, &file)) return false;
    for (int j = 1; j < 10; ++j)
        for (int i = 1; i < 10; ++i) {
            const int x = size[0] * i / 10, y = size[1] * j / 10;
            const uint32_t c = file.at(x, y), p = pixel(x, y);
            if (std::abs(int(c & 255) - int(p >> 11 << 3)) > 12 || std::abs(int(c >> 8 & 255) - int((p >> 5 & 63) << 2)) > 12 || std::abs(int(c >> 16 & 255) - int((p & 31) << 3)) > 12)
                return false;
        }
    return answer = true;
}

// Prepares the enlarged picture for the current size of the screen. False if there is nothing to fill.
bool prepare(const uint8_t *background) {
    const SIZE view = viewSize(), page = pageSize(view);
    const RECT shown = shownOfPage();
    const double scene = std::max(double(shown.right - shown.left) / (kLargest.width - 2 * kEdge), double(shown.bottom - shown.top) / kLargest.height), logo = double(page.cx) / kLargest.width;
    if (scene < logo * 1.01) return false;     // 4:3
    if (EqualRect(&shown, &g_wide.place)) return true;
    g_wide = {};
    g_wide.place = shown;
    g_wide.scene = scene;
    g_wide.logo = logo;
    // The top stays: there are the trees and the space for the logo. What does not fit is missing at the bottom.
    g_wide.sceneX = (shown.right - shown.left - kLargest.width * scene) / 2;
    g_wide.logoX = (view.cx - page.cx) / 2 - shown.left + kBox.left * logo;
    g_wide.logoY = (view.cy - page.cy) / 2 - shown.top + kBox.top * logo;
    try {
        if (compose(g_wide, background)) return true;
    } catch (const std::bad_alloc &) {
    }
    logLine("the picture of the main menu stays as it is");
    g_wide = {};
    return g_available = false;
}

// --- the picture in HD ------------------------------------------------------------------------------------------

// A mask at every pixel of the enlarged box.
void addOpacity(Pixels &pixels, const Pixels &masks, int channel, bool multiply) {
    for (int y = 0; y < pixels.height; ++y)
        for (int x = 0; x < pixels.width; ++x) {
            const float part = maskAt(masks, channel, (x + 0.5) / kScale - 0.5, (y + 0.5) / kScale - 0.5);
            uint32_t &p = pixels.data[size_t(y) * pixels.width + x];
            const Colour c = colourOf(p);
            const float factor = multiply ? part : 1;
            p = uint32_t(c.r * factor + 0.5f) | uint32_t(c.g * factor + 0.5f) << 8 | uint32_t(c.b * factor + 0.5f) << 16 | uint32_t(part * 255 + 0.5f) << 24;
        }
}

// The logo from the HD pack.
bool renderLogo(ID3D11Device *device, const HdImage &whole, const Pixels &masks, Pixels *to) {
    if (!renderPack(device, whole, kBox.left, kBox.top, kBoxWidth * kScale, kBoxHeight * kScale, kScale, to)) return false;
    addOpacity(*to, masks, 0, true);
    return true;
}

// All layers or only the original: the enlarged scene alone would show the enlarged logo.
std::vector<std::shared_ptr<HdImage>> buildImages(ID3D11Device *device, const Wide &to) {
    Pixels shown;
    shown.width = to.place.right - to.place.left;
    shown.height = to.place.bottom - to.place.top;
    for (const uint32_t p : to.colours) {
        const uint32_t r = p >> 11, g = p >> 5 & 63, b = p & 31;
        shown.data.push_back(0xff000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2));
    }
    const auto whole = packImage(device, kBank, kLargest.number);
    Pixels behind, masks, logo;
    ComPtr<ID3D11ShaderResourceView> behindView, logoView;
    if (whole && whole->width == kLargest.width && whole->height == kLargest.height && readResources(&behind, &masks) && renderLogo(device, *whole, masks, &logo)) {
        addOpacity(behind, masks, 1, false);
        behindView = textureOf(device, behind, kMips);
        logoView = textureOf(device, logo, kMips);
    }
    const bool complete = behindView && logoView;
    auto scene = layer(complete ? whole->hd : nullptr, complete ? whole->hdWidth : 0, complete ? whole->hdHeight : 0, to.scene,
                       to.sceneX + (complete ? whole->left * to.scene : 0), complete ? whole->top * to.scene : 0);
    scene->width = shown.width;
    scene->height = shown.height;
    scene->original = textureOf(device, shown, 1);
    std::vector<std::shared_ptr<HdImage>> images{scene};
    if (!complete) return images;
    images.push_back(layer(behindView, behind.width, behind.height, to.scene, to.sceneX + kBox.left * to.scene, kBox.top * to.scene));
    images.push_back(layer(logoView, logo.width, logo.height, to.logo, to.logoX, to.logoY));
    images.back()->figure = true;           // colours multiplied by their opacity
    return images;
}

} // namespace

void startMainMenu() {
    if (callMatches(kFormatCall, kFormat) && callMatches(kDrawCall, kDrawText) && callMatches(kHintCall, kDrawHint)) {
        redirectCall(kFormatCall, kFormat, reinterpret_cast<void *>(&formatVersion));
        redirectCall(kDrawCall, kDrawText, reinterpret_cast<void *>(&drawVersion));
        redirectCall(kHintCall, kDrawHint, reinterpret_cast<void *>(&drawHint));
    } else {
        g_available = false;
        logLine("main menu as in the original, unknown game version");
    }
}

bool changeMenuImage(const uint32_t *arguments, uint32_t caller, uint32_t *changed, bool *wide) {
    const bool bar = caller == kDrawsBar || caller == kDrawsBarPart;
    if (!bar && caller != kDrawsMenu && caller != kDrawsLoading) return false;
    std::copy(arguments, arguments + kImageArguments, changed);
    if (bar) {
        changed[2] -= hiddenBelow();
        return true;
    }
    const auto *image = reinterpret_cast<const uint8_t *>(arguments[0]);
    int16_t width;
    memcpy(&width, image + 8, sizeof width);
    if (width > pageSize(viewSize()).cx) *wide = true;      // a saved game shows its own picture, as wide as the screen was
    if (!g_available) return false;
    const int number = caller == kDrawsMenu ? *reinterpret_cast<const int *>(*reinterpret_cast<const uint32_t *>(kMenu) + 0x34) : 0;
    const bool known = std::any_of(std::begin(kBackgrounds), std::end(kBackgrounds), [&](const Background &b) { return number ? b.number == number : shows(image, b); });
    if (!known || !prepare(image)) return false;
    changed[0] = reinterpret_cast<uint32_t>(g_wide.sprite.data());
    changed[1] = g_wide.place.left;
    changed[2] = g_wide.place.top;
    return *wide = true;
}

const std::vector<std::shared_ptr<HdImage>> &menuImages(ID3D11Device *device, uint32_t address) {
    static const std::vector<std::shared_ptr<HdImage>> none;
    if (g_wide.sprite.empty() || address != reinterpret_cast<uint32_t>(g_wide.sprite.data())) return none;
    if (g_wide.images.empty()) g_wide.images = buildImages(device, g_wide);
    return g_wide.images;
}

void tidyMenu(bool shown) {
    g_unused = shown ? 0 : std::min(g_unused + 1, kIdle);
    if (g_unused == kIdle) forgetMenuImages();
}

void forgetMenuImages() { g_wide.images.clear(); }
