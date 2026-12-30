#include "hd_world.h"
#include "flames.h"
#include "gpu_times.h"
#include "hd_images.h"
#include "journal.h"
#include "main_menu.h"
#include "motion.h"
#include "settings.h"
#include "trade_window.h"
#include "weather.h"
#include "window_parts.h"
#include "shaders/world.h"   // made by build.ps1 from world.hlsl

#include <algorithm>
#include <climits>
#include <cmath>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

constexpr int kTile = 64;

enum Kind { kPlain, kLamp, kUnknown };    // what may glow: nothing, everything bright, or bright and colorful things
struct Item { std::shared_ptr<HdImage> image; int x, y; bool mirrored, flipped; float opacity; Kind kind = kPlain; const RECT *clip = nullptr; float rise = -1; float sparks = 0; int mover = -1; int line = -1; };    // line: a line of light instead of an image
// The shadow of an image on the floor. The original draws the outline once more: upright things at half the height and slanted to the
// right, the others as they are. `lift` is how high the thing is above the floor.
struct Shadow { std::shared_ptr<HdImage> image; int x, y, lift; bool upright, mirrored, flipped; };
// Fog of the game: how dense it is at the corners of the floor tiles, 0 to 1.
struct Fog { std::vector<float> density; int columns = 0, rows = 0; };
struct Scene { std::vector<Item> floor, sprites; std::vector<Shadow> shadows; POINT camera; };
Fog g_fog;
bool g_noWater = false, g_noWeather = false;       // no memory for our fog and rain: those of the original stay
float g_rain = 0;               // follows the amount of rain, without jumps
std::vector<float> g_indoors;   // per tile, one more on every side than the picture needs; empty if it does not rain
float g_mood[3] = {1, 1, 1};    // colour of the time of day, 1 changes nothing
std::vector<float> g_water;     // the same for water; empty if there is none or it shall not move
SIZE g_tilesSize{};
Scene g_scene;
bool g_recorded = false;
// Return addresses in div.exe 1.0.0.62 of the calls that draw a single letter and a finished line of text.
constexpr uint32_t kDrawsLetter = 0x49456d, kDrawsLine = 0x55ea3c;
// Lines at the edge of a scrolled page in the journal, cut off at the top and at the bottom.
constexpr uint32_t kDrawsCutTop = 0x4797cb, kDrawsCutBottom = 0x479882;
// The same into the buffer of a window, also from an input field, and the call that shows such a buffer.
constexpr uint32_t kLetterIntoWindow = 0x494609, kLineIntoWindow = 0x55eacd, kInputIntoWindow = 0x46362a;
std::vector<Item> g_interfaceItems;
SIZE g_interfaceSize{};         // of the picture they belong to
std::deque<RECT> g_clips;          // areas the items are cut off at
struct Noted { uint32_t address; int x, y, depth; uint32_t flags, caller; };
std::vector<Noted> g_noted;     // since the start of the picture

// --- reading what the original has drawn -------------------------------------------------------------------------------

template <class T> T field(const void *object, int offset) {
    T value;
    memcpy(&value, static_cast<const uint8_t *>(object) + offset, sizeof value);
    return value;
}

struct Drawn { uint32_t address; int x, y; uint32_t flags; int depth, alpha, lift; bool lies; int line = -1; };

constexpr uint32_t kMirrored = 0x20, kFlipped = 0x40, kFloorPart = 0x2000, kShadow = 8;
// Shadows are entries of their own, or an image draws its shadow with it. Either way a flag tells whether it stands upright.
constexpr uint32_t kIsShadow = 0x10000, kUprightShadow = 0x20000, kOnlyShadow = 0x80000, kUpright = 0x80, kNoShadow = 0xa0c000;

Drawn drawnFrom(const uint8_t *parameters) {
    return {field<uint32_t>(parameters, 0), field<int>(parameters, 4), field<int>(parameters, 8),
            field<uint32_t>(parameters, 0x10), field<int>(parameters, 0x24), field<int>(parameters, 0x28),
            field<int>(parameters, 0x20), (field<int>(parameters, 0x14) & 3) == 1};
}

// The original knows four steps. Below the last one it draws nothing.
float opacityOf(int alpha) { return alpha >= 0xe0 ? 1.0f : alpha >= 0xa0 ? 0.75f : alpha >= 0x60 ? 0.5f : alpha >= 0x20 ? 0.25f : 0; }

// Pictures drawn with their own colours. Everything else (silhouettes, glow, reflections) comes with the light. A sprite with the
// shadow flag throws one, but is drawn like any other.
bool plain(uint32_t flags) {
    return !(flags & 0xa9c000) && (!(flags & kFloorPart) || (flags & 2));
}

struct Tile { uint32_t base, overlay; int x, y; };

// Lightning, magic fire: the game draws them as lines of light, a new shape for every picture.
struct GlowLine { int x[2], y[2], width[2], depth; uint16_t colour; };
std::vector<GlowLine> g_lines;      // of this picture, the lowest first
const uint8_t *g_takesLines = nullptr;      // the sprite list of the original while it draws the world
uint32_t g_worldTarget = 0;         // video memory of the world while drawn lines belong to it

// The lists of the original renderer, in the order it draws them. Offsets in slash4.dll of release 1.0.0.62.
void readLists(const uint8_t *container, std::vector<Tile> *floor, std::vector<Drawn> *sprites, std::vector<Drawn> *shadows) {
    const auto *ground = field<const uint8_t *>(container, 0x10);
    int x = field<int>(ground, 0x34) - field<int>(ground, 0x2c), y = field<int>(ground, 0x38) - field<int>(ground, 0x30);
    const int left = x, width = field<int>(ground, 0x14), height = field<int>(ground, 0x18);
    const auto *cell = field<const uint8_t *const *>(ground, 0x3c);
    const bool spare = field<int>(ground, 0x58) != 0;   // the row has a cell more than the picture needs
    std::map<std::pair<int, int>, size_t> places;
    for (; y < height; y += kTile) {
        for (x = left; x < width; x += kTile, ++cell) {
            if (field<int>(*cell, 0x6c)) continue;  // nothing there
            places[{x, y}] = floor->size();
            floor->push_back({field<uint32_t>(*cell, 0x58), field<uint32_t>(*cell, 0x5c), x, y});
        }
        cell += spare;
    }

    const auto *list = field<const uint8_t *>(container, 0x18);
    const auto *const *records = field<const uint8_t *const *>(list, 0x40);
    const auto *const *extra = field<const uint8_t *const *>(list, 0xb0);
    const int count = field<int>(list, 0x7c), extraCount = field<int>(list, 0xac);
    size_t line = 0;
    auto linesBelow = [&](int depth) {      // the original draws them before the first sprite that is nearer
        for (; line < g_lines.size() && g_lines[line].depth > depth; ++line) {
            Drawn d{};
            d.line = int(line);
            sprites->push_back(d);
        }
    };
    for (int i = 0, k = 0; i < count || k < extraCount;) {
        if (i < count && field<int>(records[i], 8)) { // kept from an earlier picture
            ++i;
            continue;
        }
        const bool fromExtra = k < extraCount && (i >= count || field<int>(records[i], 0x30) <= field<int>(extra[k], 0x24));
        const Drawn d = drawnFrom(fromExtra ? extra[k++] : records[i++] + 0xc);
        linesBelow(d.depth);
        if ((d.flags & kFloorPart) && !(d.flags & (kShadow | 2))) {
            // An overlay the original submits as sprite of its own. The packs know the floor with its overlay.
            const auto place = places.find({d.x, d.y});
            if (place != places.end() && d.alpha == 0xff) (*floor)[place->second].overlay = d.address;
        } else if (plain(d.flags) && opacityOf(d.alpha) > 0) {
            sprites->push_back(d);
        }
        // The original draws shadows for the first list only, and none for glowing or single-coloured images.
        if (!fromExtra && !(d.flags & kNoShadow) && (d.flags & (kIsShadow | kShadow | kOnlyShadow))) shadows->push_back(d);
    }
    linesBelow(INT_MIN);
}

bool readListsSafely(const uint8_t *container, std::vector<Tile> *floor, std::vector<Drawn> *sprites, std::vector<Drawn> *shadows) {
    __try {
        readLists(container, floor, sprites, shadows);
        return true;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

// --- Direct3D ----------------------------------------------------------------------------------------------------

struct Constants { float scale[2], offset[2], worldSize[2], factor, detail, outputOffset[2], view, glow, softness, clock, camera[2], weather[4], extra[4], mood[4]; };
static_assert(sizeof(Constants) % 16 == 0);
struct FigureConstants { int place[kFigureLayers][4], perPixel, step, unused[2]; };
static_assert(sizeof(FigureConstants) == 96);
struct Instance { float place[4], area[4], size[2], opacity, id, kind, rise = -1, shift[2]{}; };

constexpr float kCalmTime = 350;     // ms in which the light around a flame follows it most of the way
constexpr int kGlowSteps = 6, kFarGlow = 2;   // the light far away starts at this step

struct Target {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> view;
    SIZE size{};
};

struct Graphics {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11VertexShader> itemVertex, wholeVertex, shadowVertex;
    ComPtr<ID3D11PixelShader> originalPixel, linePixel, lineGlow, sharpPixel, hdPixel, figurePixel, stackPixel, floorDetail, floorPixel, floorLightPixel, shadowPixel, shadowNear, softShadowPixel, flickerPixel, flickerGain, flickerApply, fogPixel, airPixel, rainPixel, waterPixel, sparkPixel, moodPixel, warpPixel, groundPixel, lightPixel, glowSource, glowCalm,
        glowStep, glowPixel, interfaceSharp, interfaceHd, interfaceFigure, interfacePixel;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> constants, figureConstants, instances;
    UINT capacity = 0;
    ComPtr<ID3D11SamplerState> nearest, smooth;
    ComPtr<ID3D11BlendState> over, add, shine, highest;
    ComPtr<ID3D11RasterizerState> bothSides;
    Target plain, plainIds, floor, ground, picture, light, added, floorLit, floorPlain;
    Target shadows, shadowsAcross, shadowsNear, softLit, softPlain;
    Target flicker, flickerGainMap; // half as large as the world
    Target fogDensity, indoors, water;  // one pixel per corner of a tile, the others one per tile
    Target air;                 // an eighth as large as the world
    Target warp;                // a quarter as large as the world
    Target before;              // copy of the picture for effects that move it
    ComPtr<ID3D11ShaderResourceView> noise;
    ComPtr<ID3D11SamplerState> repeated;
    Target interfacePlain, interfaceImages, interfacePicture;
    Target glow[kGlowSteps];    // each half as large as the one before, the first half as large as the world
    Target calm[2];             // light around fire of this picture and the last one, in turn
} g;
bool g_started = false;

template <size_t Size> bool vertexShader(const BYTE (&code)[Size], ComPtr<ID3D11VertexShader> *shader) {
    return SUCCEEDED(g.device->CreateVertexShader(code, Size, nullptr, &*shader));
}

template <size_t Size> bool pixelShader(const BYTE (&code)[Size], ComPtr<ID3D11PixelShader> *shader) {
    return SUCCEEDED(g.device->CreatePixelShader(code, Size, nullptr, &*shader));
}

bool ensureTarget(Target &t, SIZE size, DXGI_FORMAT format) {
    if (t.texture && t.size.cx == size.cx && t.size.cy == size.cy) return true;
    t = {};
    D3D11_TEXTURE2D_DESC d{};
    d.Width = size.cx;
    d.Height = size.cy;
    d.MipLevels = d.ArraySize = 1;
    d.Format = format;
    d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    HRESULT hr = g.device->CreateTexture2D(&d, nullptr, &t.texture);
    if (SUCCEEDED(hr)) hr = g.device->CreateRenderTargetView(t.texture.Get(), nullptr, &t.target);
    if (SUCCEEDED(hr)) hr = g.device->CreateShaderResourceView(t.texture.Get(), nullptr, &t.view);
    if (FAILED(hr)) {
        logLine("HD target %ldx%ld failed: %08lx", size.cx, size.cy, hr);
        t = {};
        return false;
    }
    t.size = size;
    return true;
}

bool ensureTargets(SIZE world, SIZE output) {
    return ensureTarget(g.plain, world, DXGI_FORMAT_R8G8B8A8_UNORM) && ensureTarget(g.plainIds, world, DXGI_FORMAT_R16G16B16A16_FLOAT) &&
           ensureTarget(g.floor, world, DXGI_FORMAT_R8G8B8A8_UNORM) &&
           ensureTarget(g.light, world, DXGI_FORMAT_R8G8B8A8_UNORM) &&
           ensureTarget(g.floorLit, world, DXGI_FORMAT_R8G8B8A8_UNORM) && ensureTarget(g.floorPlain, world, DXGI_FORMAT_R8G8B8A8_UNORM) &&
           ensureTarget(g.added, world, DXGI_FORMAT_R16G16B16A16_FLOAT) &&
           // The additions to the floor are signed, so this one needs a format for negative numbers.
           ensureTarget(g.ground, output, DXGI_FORMAT_R16G16B16A16_FLOAT) &&
           ensureTarget(g.picture, output, DXGI_FORMAT_R16G16B16A16_FLOAT);
}

// Slow and irregular, between about -1 and 1.
float flickering(double seconds, double phase) {
    return float(0.62 * std::sin(seconds * 3.7 + phase) + 0.3 * std::sin(seconds * 8.3 + phase * 1.7) + 0.08 * std::sin(seconds * 17.9 + phase * 2.9));
}

// A lamp, followed over time. The pictures of a flame differ in size and place, so its light must not depend on the current one.
struct Lamp {
    double x, bottom;       // in the world, from the picture seen first; the lower edge hardly moves
    float height, tallest;  // of its pictures so far; `height` approaches `tallest`
    double clock = 0;
    float sparks = 0;
    float weight = 0;       // rises when the lamp comes into view and falls when it leaves, so that nothing jumps
    bool seen = true;
};
std::vector<Lamp> g_lamps;

void followLamps() {
    static ULONGLONG last = 0;
    const ULONGLONG now = GetTickCount64();
    const float passed = std::min<ULONGLONG>(now - last, 100) / 1000.f;
    last = now;
    for (Lamp &l : g_lamps) l.seen = false;
    for (const Item &i : g_scene.sprites) {
        if (i.kind != kLamp || i.flipped) continue;     // not its mirror image
        const float height = float(i.image->height);
        const double x = i.x + g_scene.camera.x + i.image->width / 2.0, bottom = i.y + g_scene.camera.y + height;
        // Lamps closer together than this share one light.
        const auto known = std::find_if(g_lamps.begin(), g_lamps.end(), [&](const Lamp &l) { return std::abs(l.x - x) < 24 && std::abs(l.bottom - bottom) < 24; });
        if (known == g_lamps.end()) {
            g_lamps.push_back({x, bottom, height, height});
            g_lamps.back().sparks = i.sparks;
        } else {
            known->seen = true;
            known->tallest = std::max(known->tallest, height);
            known->sparks = std::max(known->sparks, i.sparks);
        }
    }
    for (Lamp &l : g_lamps) {
        l.height += (l.tallest - l.height) * std::min(passed * 3, 1.f);
        l.weight = std::clamp(l.weight + (l.seen ? passed : -passed) * 2, 0.f, 1.f);
        l.clock += passed * (l.height < 40 ? 1.35 : 1);
    }
    g_lamps.erase(std::remove_if(g_lamps.begin(), g_lamps.end(), [](const Lamp &l) { return !l.seen && l.weight <= 0; }), g_lamps.end());
}

// The light around a lamp, with its state at this moment.
Instance flickerInstance(const Lamp &lamp) {
    const float candle = std::clamp((44 - lamp.height) / 8, 0.f, 1.f);   // 1 for candles, which are quicker and weaker
    const double phase = lamp.x * 0.081 + lamp.bottom * 0.113, time = lamp.clock;
    const float strength = float(lightFlicker()) * (1 - 0.4f * candle) * lamp.weight;
    const float reach = (170 - 60 * candle) * (1 + 0.08f * strength * flickering(time * 0.8, phase + 1));
    const float x = float(lamp.x - g_scene.camera.x) + 5 * strength * flickering(time * 0.6, phase * 1.3 + 2);
    const float y = float(lamp.bottom - g_scene.camera.y) - lamp.height * 2 / 3 + 3 * strength * flickering(time * 0.5, phase * 0.7 + 5);
    return {{x - reach, y - reach, x + reach, y + reach}, {0, 0, 1, 1}, {}, 0.13f * strength * flickering(time, phase), 0, 0};
}

// The air above a fire, where its sparks fly.
Instance sparkInstance(const Lamp &lamp) {
    const float x = float(lamp.x - g_scene.camera.x), y = float(lamp.bottom - g_scene.camera.y) - lamp.height * 0.55f;
    const float seed = float(std::fmod(lamp.x * 0.37 + lamp.bottom * 0.73, 512.0));
    return {{x - 48, y - 150, x + 48, y + 10}, {0, 0, 1, 1}, {}, lamp.sparks * lamp.weight * std::min(float(g_settings.sparksStrength) * 2, 2.f), seed, 0};
}

bool ensureFlicker(SIZE world) {
    const SIZE half{(world.cx + 1) / 2, (world.cy + 1) / 2};
    return ensureTarget(g.flicker, half, DXGI_FORMAT_R16_FLOAT) && ensureTarget(g.flickerGainMap, half, DXGI_FORMAT_R16_FLOAT);
}

// Soft noise that repeats, 0 to 1, for the clouds in the fog.
bool ensureNoise() {
    if (g.noise) return true;
    constexpr int kSize = 256;
    std::vector<float> sum(kSize * kSize);
    uint32_t seed = 1;
    float share = 1;
    for (int cells = 4; cells <= 64; cells *= 2, share *= 0.55f) {
        std::vector<float> lattice(cells * cells);
        for (float &v : lattice) v = float((seed = seed * 1664525 + 1013904223) >> 16) / 65535.f;
        const int step = kSize / cells;
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x) {
                auto eased = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
                const int left = x / step, top = y / step, right = (left + 1) % cells, below = (top + 1) % cells;
                const float u = eased(float(x % step) / step), v = eased(float(y % step) / step);
                sum[y * kSize + x] += share * ((lattice[top * cells + left] * (1 - u) + lattice[top * cells + right] * u) * (1 - v) +
                                               (lattice[below * cells + left] * (1 - u) + lattice[below * cells + right] * u) * v);
            }
    }
    const auto [low, high] = std::minmax_element(sum.begin(), sum.end());
    const float least = *low, range = *high - *low;
    std::vector<uint8_t> pixels(sum.size());
    std::transform(sum.begin(), sum.end(), pixels.begin(), [&](float v) { return uint8_t((v - least) / range * 255 + 0.5f); });
    D3D11_TEXTURE2D_DESC d{kSize, kSize, 1, 1, DXGI_FORMAT_R8_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    const D3D11_SUBRESOURCE_DATA data{pixels.data(), kSize, 0};
    ComPtr<ID3D11Texture2D> texture;
    D3D11_SAMPLER_DESC s{};
    s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    s.MaxLOD = D3D11_FLOAT32_MAX;
    return SUCCEEDED(g.device->CreateSamplerState(&s, &g.repeated)) && SUCCEEDED(g.device->CreateTexture2D(&d, &data, &texture)) &&
           SUCCEEDED(g.device->CreateShaderResourceView(texture.Get(), nullptr, &g.noise));
}

bool ensureShadows(SIZE world) {
    return ensureTarget(g.shadows, world, DXGI_FORMAT_R16G16_FLOAT) && ensureTarget(g.shadowsAcross, world, DXGI_FORMAT_R16G16_FLOAT) &&
           ensureTarget(g.shadowsNear, world, DXGI_FORMAT_R16G16_FLOAT) && ensureTarget(g.softLit, world, DXGI_FORMAT_R16G16B16A16_FLOAT) &&
           ensureTarget(g.softPlain, world, DXGI_FORMAT_R16G16B16A16_FLOAT);
}

bool ensureGlow(SIZE world) {
    for (Target &t : g.glow) {
        world = {std::max<LONG>((world.cx + 1) / 2, 1), std::max<LONG>((world.cy + 1) / 2, 1)};
        if (!ensureTarget(t, world, DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
    }
    for (Target &t : g.calm)
        if (!ensureTarget(t, g.glow[0].size, DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
    return true;
}

// Cuts off what lies outside of the area of an item.
void cut(Instance &i, const RECT *clip) {
    if (!clip) return;
    const float edges[] = {float(clip->left), float(clip->top), float(clip->right), float(clip->bottom)};
    for (int axis = 0; axis < 2; ++axis) {
        float &from = i.place[axis], &to = i.place[axis + 2], &first = i.area[axis], &last = i.area[axis + 2];
        const float length = to - from, start = first, span = last - first;
        const float a = std::clamp(edges[axis], from, to), b = std::clamp(edges[axis + 2], a, to);
        if (length <= 0) continue;
        first = start + span * (a - from) / length;
        last = start + span * (b - from) / length;
        from = a;
        to = b;
    }
}

Instance originalInstance(const Item &item, int id) {
    const float w = float(item.image->width), h = float(item.image->height);
    return {{float(item.x), float(item.y), item.x + w, item.y + h},
            {item.mirrored ? 1.f : 0.f, item.flipped ? 1.f : 0.f, item.mirrored ? 0.f : 1.f, item.flipped ? 0.f : 1.f},
            {w, h}, item.opacity, float(id), float(item.kind), item.rise};
}

Instance hdInstance(const Item &item, int id) {
    const HdImage &image = *item.image;
    Instance i = originalInstance(item, id);
    const float w = image.hdWidth / 4.f * image.enlarged, h = image.hdHeight / 4.f * image.enlarged;
    const float x = item.x + image.shiftX + (item.mirrored ? image.width - image.left - w : image.left);
    const float y = item.y + image.shiftY + (item.flipped ? image.height - image.top - h : image.top);
    const float place[] = {x, y, x + w, y + h};
    std::copy(place, place + 4, i.place);
    i.size[0] = float(image.hdWidth);
    i.size[1] = float(image.hdHeight);
    return i;
}

Instance lineInstance(const GlowLine &l, int id) {
    const float x = l.x[0] + 0.5f, y = l.y[0] + 0.5f, dx = float(l.x[1] - l.x[0]), dy = float(l.y[1] - l.y[0]);
    const float wide = l.width[1] / 2 + 1.f, room = std::max(wide, l.width[0] / 2 + 1.f);
    Instance i{};
    const float place[] = {std::min(x, x + dx) - room, std::min(y, y + dy) - room, std::max(x, x + dx) + room, std::max(y, y + dy) + room};
    for (int k = 0; k < 4; ++k) {
        i.place[k] = place[k];
        i.area[k] = place[k] - (k & 1 ? y : x);
    }
    i.size[0] = dx;
    i.size[1] = dy;
    i.opacity = l.colour;
    i.id = float(id);
    i.kind = wide;
    i.shift[0] = l.width[0] / 2 + 1.f;
    return i;
}

// Stacks the layers of a figure, once per image. Changes render targets, shaders and blending.
void stackFigure(ID3D11DeviceContext *context, HdImage &image) {
    D3D11_TEXTURE2D_DESC d{};
    d.Width = image.width * 4;
    d.Height = image.height * 4;
    d.MipLevels = 3;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    HRESULT hr = g.device->CreateTexture2D(&d, nullptr, &texture);
    if (SUCCEEDED(hr)) hr = g.device->CreateShaderResourceView(texture.Get(), nullptr, &view);
    ID3D11ShaderResourceView *sources[3 + kFigureLayers]{image.original.Get()};
    int sizes[kFigureLayers][2]{};
    for (size_t i = 0; i < image.layers.size(); ++i) {
        sources[3 + i] = image.layers[i].texture.Get();
        ComPtr<ID3D11Resource> resource;
        ComPtr<ID3D11Texture2D> layer;
        sources[3 + i]->GetResource(&resource);
        resource.As(&layer);
        D3D11_TEXTURE2D_DESC l;
        layer->GetDesc(&l);
        sizes[i][0] = l.Width;
        sizes[i][1] = l.Height;
    }
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(g.wholeVertex.Get(), nullptr, 0);
    context->PSSetShader(g.stackPixel.Get(), nullptr, 0);
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context->RSSetState(g.bothSides.Get());
    context->PSSetConstantBuffers(1, 1, g.figureConstants.GetAddressOf());
    for (int step = 0; step < 3 && SUCCEEDED(hr); ++step) {
        const D3D11_RENDER_TARGET_VIEW_DESC part{d.Format, D3D11_RTV_DIMENSION_TEXTURE2D, {UINT(step)}};
        ComPtr<ID3D11RenderTargetView> target;
        hr = g.device->CreateRenderTargetView(texture.Get(), &part, &target);
        if (FAILED(hr)) break;
        FigureConstants c{};
        for (size_t i = 0; i < image.layers.size(); ++i) {
            const int place[] = {image.layers[i].left, image.layers[i].top, sizes[i][0] >> step, sizes[i][1] >> step};
            std::copy(place, place + 4, c.place[i]);
        }
        c.perPixel = 4 >> step;
        c.step = step;
        context->UpdateSubresource(g.figureConstants.Get(), 0, nullptr, &c, 0, 0);
        context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        const D3D11_VIEWPORT viewport{0, 0, float(d.Width >> step), float(d.Height >> step), 0, 1};
        context->RSSetViewports(1, &viewport);
        context->PSSetShaderResources(0, 3 + kFigureLayers, sources);
        context->Draw(3, 0);
    }
    ID3D11ShaderResourceView *const none[3 + kFigureLayers]{};
    context->PSSetShaderResources(0, 3 + kFigureLayers, none);
    context->OMSetRenderTargets(0, nullptr, nullptr);
    if (FAILED(hr)) logLine("stacking a figure of %dx%d failed: %08lx", image.width, image.height, hr);
    finishFigure(image, SUCCEEDED(hr) ? view.Get() : nullptr);
}

// The items of a picture as rectangles for the graphics card.
bool uploadInstances(ID3D11DeviceContext *context, const std::vector<Instance> &instances) {
    if (instances.size() > g.capacity) {
        g.capacity = static_cast<UINT>(instances.size() * 2);
        const D3D11_BUFFER_DESC b{UINT(g.capacity * sizeof(Instance)), D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER,
                                  D3D11_CPU_ACCESS_WRITE};
        g.instances.Reset();
        if (FAILED(g.device->CreateBuffer(&b, nullptr, &g.instances))) {
            g.capacity = 0;
            return false;
        }
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(context->Map(g.instances.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    memcpy(m.pData, instances.data(), instances.size() * sizeof(Instance));
    context->Unmap(g.instances.Get(), 0);
    return true;
}

// Drawing steps that world and interface share.
struct Painter {
    ID3D11DeviceContext *context;
    SIZE source;    // size of the original picture

    void start() const {
        context->VSSetConstantBuffers(0, 1, g.constants.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, g.constants.GetAddressOf());
        ID3D11SamplerState *samplers[] = {g.nearest.Get(), g.smooth.Get()};
        context->PSSetSamplers(0, 2, samplers);
        context->RSSetState(g.bothSides.Get());
    }
    void begin(const Target &first, const Target *second, float scale, float left, float top) const {
        ID3D11ShaderResourceView *const none[12]{};
        context->PSSetShaderResources(0, 12, none);  // may be the targets
        ID3D11RenderTargetView *targets[] = {first.target.Get(), second ? second->target.Get() : nullptr};
        context->OMSetRenderTargets(2, targets, nullptr);
        const float w = float(first.size.cx), h = float(first.size.cy);
        const D3D11_VIEWPORT viewport{0, 0, w, h, 0, 1};
        context->RSSetViewports(1, &viewport);
        const Constants c{{2 * scale / w, -2 * scale / h}, {2 * left / w - 1, 1 - 2 * top / h},
                          {float(source.cx), float(source.cy)}, scale, float(hdDetail()), {left, top}, float(g_settings.hdView), float(glowStrength()),
                          float(shadowSoftness()), float(GetTickCount64() % 4000000 / 1000.0),
                          {float(g_scene.camera.x & 8191), float(g_scene.camera.y & 8191)},
                          {float(g_settings.fogStrength), g_rain, float(g_settings.rainStrength * 1.4), heroIndoors() ? 1.f : 0.f},
                          {g_water.empty() ? 0 : float(g_settings.waterStrength * 2),
                           effectsEnabled() && g_settings.relief && !g_noWeather ? float(g_settings.reliefStrength * 2) : 0},
                          {g_mood[0], g_mood[1], g_mood[2], 0}};
        context->UpdateSubresource(g.constants.Get(), 0, nullptr, &c, 0, 0);
    }
    void items() const {
        const UINT stride = sizeof(Instance), offset = 0;
        context->IASetInputLayout(g.layout.Get());
        context->IASetVertexBuffers(0, 1, g.instances.GetAddressOf(), &stride, &offset);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        context->VSSetShader(g.itemVertex.Get(), nullptr, 0);
    }
    void whole(ID3D11PixelShader *shader, ID3D11BlendState *blend = nullptr) const {
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(g.wholeVertex.Get(), nullptr, 0);
        context->PSSetShader(shader, nullptr, 0);
        context->OMSetBlendState(blend, nullptr, 0xffffffff);
        context->Draw(3, 0);
    }
    // Back to what the presenter expects.
    void finish() const {
        ID3D11ShaderResourceView *const none[12]{};
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->PSSetShaderResources(0, 12, none);
        context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
        context->IASetInputLayout(nullptr);
        context->RSSetState(nullptr);
    }
};

} // namespace

// Without packs everything is drawn from the images of the original, so that the effects still work.
bool hdAvailable() { return g_started; }
bool hdEnabled() { return g_settings.hd && hdAvailable(); }

void setHdEnabled(bool enabled) {
    if (enabled == g_settings.hd) return;
    if (!enabled) {
        dropScene();
        dropInterface();
    }
    g_settings.hd = enabled;
    saveSetting("hd", enabled);
}

bool effectsEnabled() { return g_settings.effects; }

void setEffectsEnabled(bool enabled) {
    if (enabled == g_settings.effects) return;
    g_settings.effects = enabled;
    saveSetting("effects", enabled);
}

double glowStrength() { return g_settings.glow; }

void setGlowStrength(double strength) {
    strength = std::clamp(std::round(strength * 20) / 20, 0.0, 1.0);
    if (strength == g_settings.glow) return;
    g_settings.glow = strength;
    saveSetting("glow", static_cast<int>(std::lround(strength * 100)));
}

double shadowSoftness() { return g_settings.shadowSoftness; }

void setShadowSoftness(double softness) {
    softness = std::clamp(std::round(softness * 20) / 20, 0.0, 1.0);
    if (softness == g_settings.shadowSoftness) return;
    g_settings.shadowSoftness = softness;
    saveSetting("shadow_softness", static_cast<int>(std::lround(softness * 100)));
}

double lightFlicker() { return g_settings.lightFlicker; }
bool sparksFly() { return g_settings.sparks && g_settings.sparksStrength > 0; }
bool lightFlickers() { return g_settings.flicker && g_settings.lightFlicker > 0; }

void setLightFlicker(double strength) {
    strength = std::clamp(std::round(strength * 20) / 20, 0.0, 1.0);
    if (strength == g_settings.lightFlicker) return;
    g_settings.lightFlicker = strength;
    saveSetting("light_flicker", static_cast<int>(std::lround(strength * 100)));
}

double hdDetail() { return g_settings.hdDetail; }

void setHdDetail(double detail) {
    detail = std::clamp(std::round(detail * 20) / 20, 0.0, 1.0);
    if (detail == g_settings.hdDetail) return;
    g_settings.hdDetail = detail;
    saveSetting("hd_detail", static_cast<int>(std::lround(detail * 100)));
}

bool startHdWorld(ID3D11Device *device) {
    stopHdWorld();
    openPacks();
    g.device = device;
    if (!vertexShader(world_code::shadowVertex, &g.shadowVertex) || !vertexShader(world_code::itemVertex, &g.itemVertex) || !vertexShader(world_code::wholeVertex, &g.wholeVertex)) return false;
    const D3D11_INPUT_CLASSIFICATION each = D3D11_INPUT_PER_INSTANCE_DATA;
    const D3D11_INPUT_ELEMENT_DESC layout[] = {{"PLACE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, each, 1},
                                               {"AREA", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, each, 1},
                                               {"SIZE", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 32, each, 1},
                                               {"OPACITY", 0, DXGI_FORMAT_R32_FLOAT, 0, 40, each, 1},
                                               {"ID", 0, DXGI_FORMAT_R32_FLOAT, 0, 44, each, 1},
                                               {"KIND", 0, DXGI_FORMAT_R32_FLOAT, 0, 48, each, 1},
                                               {"RISE", 0, DXGI_FORMAT_R32_FLOAT, 0, 52, each, 1},
                                               {"SHIFT", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 56, each, 1}};
    device->CreateInputLayout(layout, 8, world_code::itemVertex, sizeof world_code::itemVertex, &g.layout);
    if (!pixelShader(world_code::originalPixel, &g.originalPixel) || !pixelShader(world_code::linePixel, &g.linePixel) || !pixelShader(world_code::lineGlow, &g.lineGlow) || !pixelShader(world_code::sharpPixel, &g.sharpPixel) ||
        !pixelShader(world_code::hdPixel, &g.hdPixel) || !pixelShader(world_code::floorDetail, &g.floorDetail) ||
        !pixelShader(world_code::figurePixel, &g.figurePixel) || !pixelShader(world_code::stackPixel, &g.stackPixel) ||
        !pixelShader(world_code::floorPixel, &g.floorPixel) || !pixelShader(world_code::shadowPixel, &g.shadowPixel) || !pixelShader(world_code::shadowNear, &g.shadowNear) ||
        !pixelShader(world_code::softShadowPixel, &g.softShadowPixel) || !pixelShader(world_code::flickerPixel, &g.flickerPixel) ||
        !pixelShader(world_code::flickerGain, &g.flickerGain) || !pixelShader(world_code::flickerApply, &g.flickerApply) || !pixelShader(world_code::fogPixel, &g.fogPixel) || !pixelShader(world_code::airPixel, &g.airPixel) || !pixelShader(world_code::rainPixel, &g.rainPixel) || !pixelShader(world_code::waterPixel, &g.waterPixel) || !pixelShader(world_code::sparkPixel, &g.sparkPixel) || !pixelShader(world_code::moodPixel, &g.moodPixel) || !pixelShader(world_code::warpPixel, &g.warpPixel) || !pixelShader(world_code::floorLightPixel, &g.floorLightPixel) || !pixelShader(world_code::groundPixel, &g.groundPixel) || !pixelShader(world_code::lightPixel, &g.lightPixel) ||
        !pixelShader(world_code::glowSource, &g.glowSource) || !pixelShader(world_code::glowCalm, &g.glowCalm) || !pixelShader(world_code::glowStep, &g.glowStep) || !pixelShader(world_code::glowPixel, &g.glowPixel) ||
        !pixelShader(world_code::interfaceSharp, &g.interfaceSharp) || !pixelShader(world_code::interfaceHd, &g.interfaceHd) ||
        !pixelShader(world_code::interfaceFigure, &g.interfaceFigure) || !pixelShader(world_code::interfacePixel, &g.interfacePixel))
        return false;
    const D3D11_BUFFER_DESC b{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
    device->CreateBuffer(&b, nullptr, &g.constants);
    const D3D11_BUFFER_DESC f{sizeof(FigureConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
    device->CreateBuffer(&f, nullptr, &g.figureConstants);
    D3D11_SAMPLER_DESC s{};
    s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    s.MaxLOD = D3D11_FLOAT32_MAX;
    s.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    device->CreateSamplerState(&s, &g.nearest);
    s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    s.MipLODBias = -0.5f;   // the output usually lies between two steps, prefer the sharper one
    device->CreateSamplerState(&s, &g.smooth);
    D3D11_BLEND_DESC blend{};
    blend.IndependentBlendEnable = TRUE;
    blend.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE,
                             D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    blend.RenderTarget[1] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE,
                             D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    device->CreateBlendState(&blend, &g.over);
    blend.RenderTarget[0].DestBlend = blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    blend.RenderTarget[1].RenderTargetWriteMask = 0;
    device->CreateBlendState(&blend, &g.add);
    D3D11_BLEND_DESC highest{};
    highest.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_ONE, D3D11_BLEND_OP_MAX, D3D11_BLEND_ONE,
                               D3D11_BLEND_ONE, D3D11_BLEND_OP_MAX, D3D11_COLOR_WRITE_ENABLE_ALL};
    device->CreateBlendState(&highest, &g.highest);
    D3D11_BLEND_DESC shine{};
    shine.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_SRC1_COLOR, D3D11_BLEND_OP_ADD, D3D11_BLEND_ZERO,
                             D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    device->CreateBlendState(&shine, &g.shine);
    D3D11_RASTERIZER_DESC r{};
    r.FillMode = D3D11_FILL_SOLID;
    r.CullMode = D3D11_CULL_NONE;
    device->CreateRasterizerState(&r, &g.bothSides);
    g_started = g.itemVertex && g.wholeVertex && g.layout && g.constants && g.figureConstants && g.nearest && g.smooth && g.over && g.add &&
                g.shine && g.highest && g.shadowVertex && g.bothSides;
    return g_started;
}

void stopHdWorld() {
    g_started = false;
    dropScene();
    dropInterface();
    forgetImages();
    forgetMenuImages();
    forgetJournalImages();
    forgetTradeImages();
    g = {};
}

void dropScene() {
    g_scene.floor.clear();
    g_scene.sprites.clear();
    g_scene.shadows.clear();
    g_recorded = false;
}

void dropInterface() {
    g_interfaceItems.clear();
    g_clips.clear();
    g_noted.clear();
}

void tidyHdWorld() {
    static int off = 0;
    trimImages(hdEnabled());
    off = hdEnabled() ? 0 : off + 1;
    if (off == 1200) g.interfacePlain = g.interfaceImages = g.interfacePicture = {};
    if (off == 1200) g.plain = g.plainIds = g.floor = g.ground = g.picture = g.light = g.added = g.floorLit = g.floorPlain = {};
    if (off == 1200) g.shadows = g.shadowsAcross = g.shadowsNear = g.softLit = g.softPlain = g.flicker = g.flickerGainMap = g.fogDensity = g.indoors = g.water = g.air = g.before = g.warp = {};
    if (off == 1200) {
        std::fill(std::begin(g.glow), std::end(g.glow), Target{});
        std::fill(std::begin(g.calm), std::end(g.calm), Target{});
    }
}

// Offsets in slash4.dll of release 1.0.0.62.
bool readFog(uint8_t *container, Fog *to) {
    __try {
        uint8_t *fog = field<uint8_t *>(container, 0x14);
        const int width = field<int>(fog, 0), height = field<int>(fog, 4), columns = field<int>(fog, 0x10), rows = field<int>(fog, 0x14);
        if (width <= 0 || height <= 0 || columns != (width - 1) / kTile + 3 || rows != (height - 1) / kTile + 3 || columns * rows > 4096) return false;
        auto *density = field<float *>(fog, 0x4c);
        to->columns = columns;
        to->rows = rows;
        memcpy(to->density.data(), density, columns * rows * sizeof(float));
        memset(density, 0, columns * rows * sizeof(float));
        return true;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

// Cool nights, a warm morning, a golden evening. It gets dark until 24 o'clock and light from 5 on, see dusk_light.h; these hours suit the long dusk and the original one.
void followMood(POINT camera) {
    struct Key { double hour; float colour[3]; };
    static const Key keys[] = {{0, {0.80f, 0.93f, 1.18f}},  {4.8, {0.82f, 0.93f, 1.16f}}, {6, {1.10f, 0.96f, 0.96f}}, {7.5, {1.12f, 1.00f, 0.84f}},
                               {10, {1.02f, 1.00f, 0.97f}}, {13, {1, 1, 1}},              {17, {1.03f, 1.00f, 0.94f}}, {20.5, {1.16f, 0.99f, 0.78f}},
                               {22.5, {1.14f, 0.92f, 0.86f}}, {24, {0.80f, 0.93f, 1.18f}}};
    const double hour = hourOfDay();
    const bool wanted = effectsEnabled() && hdEnabled() && g_settings.mood && hour >= 0 && camera.y < 0x8000;    // not underground
    const Key *next = keys + 1;
    while (wanted && next->hour < hour) ++next;
    const float part = wanted ? float((hour - next[-1].hour) / (next->hour - next[-1].hour)) : 0;
    for (int i = 0; i < 3; ++i) {
        const float colour = next[-1].colour[i] + (next->colour[i] - next[-1].colour[i]) * part;
        g_mood[i] = wanted ? 1 + (colour - 1) * float(g_settings.moodStrength * 2) : 1;
    }
}

// The rain, and what the tiles in the picture are, as far as it matters.
void followTiles(POINT camera, SIZE world) {
    const bool ours = hdEnabled() && effectsEnabled() && g_settings.rain && !g_noWeather;
    hideOriginalRain(ours);
    static ULONGLONG last = 0;
    const ULONGLONG now = GetTickCount64();
    const float passed = std::min<ULONGLONG>(now - last, 100) / 1000.f, wanted = ours ? float(rainAmount()) : 0;
    last = now;
    const bool above = camera.y < 0x8000;   // the lower half of a map lies underground
    g_rain = ours && above ? g_rain + std::clamp(wanted - g_rain, -passed * 0.5f, passed * 0.5f) : 0;
    followMood(camera);
    g_tilesSize = {world.cx / kTile + 4, world.cy / kTile + 4};
    auto collect = [&](std::vector<float> *to, bool (*test)(int, int)) {
        for (int y = 0; y < g_tilesSize.cy; ++y)
            for (int x = 0; x < g_tilesSize.cx; ++x)
                to->push_back(test((camera.x / kTile + x - 1) * kTile + kTile / 2, (camera.y / kTile + y - 1) * kTile + kTile / 2));
    };
    g_indoors.clear();
    if (g_rain > 0 && heroIndoors()) collect(&g_indoors, isIndoors);
    g_water.clear();
    if (hdEnabled() && effectsEnabled() && g_settings.water && g_settings.waterStrength > 0 && !g_noWater) collect(&g_water, isWater);
    if (std::find(g_water.begin(), g_water.end(), 1.f) == g_water.end()) g_water.clear();
}

void takeFog(uint8_t *container) {
    static bool unknown = false;
    g_fog.columns = 0;
    if (unknown || g_noWeather || !hdEnabled() || !effectsEnabled() || !g_settings.fog) return;
    g_fog.density.resize(4096);
    if (readFog(container, &g_fog)) return;
    unknown = true;
    g_fog.columns = 0;
    logLine("the fog stays as in the original: its data look different than expected");
}

// The figure an image belongs to, if it has moved. The image stands around the place of the figure, a mirror image hangs below it.
int moverOf(const Drawn &d, const HdImage &image, POINT camera) {
    int best = -1, distance = 60;
    const auto &all = movers();
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        const int x = std::abs(d.x + camera.x + image.width / 2 - all[i].x);
        const int y = std::abs(d.y + camera.y + (d.flags & kFlipped ? 0 : image.height) - all[i].y);
        if (x > image.width / 2 + 8 || y > 40 || x + y >= distance) continue;
        distance = x + y;
        best = i;
    }
    return best;
}

Item lineItem(int line) {
    static const auto none = std::make_shared<HdImage>();
    Item item{none, 0, 0, false, false, 1};
    item.line = line;
    return item;
}

void recordScene(const uint8_t *container, POINT camera) {
    if (!hdEnabled()) return;
    dropScene();
    g_scene.camera = camera;
    static std::vector<Tile> floor;
    static std::vector<Drawn> sprites, shadows;
    floor.clear();
    sprites.clear();
    shadows.clear();
    if (!readListsSafely(container, &floor, &sprites, &shadows)) {
        logLine("no HD from now on: the lists of the original renderer look different than expected");
        g_started = false;
        return;
    }
    try {
        for (const Tile &t : floor)
            if (auto image = floorImage(g.device.Get(), t.base, t.overlay)) g_scene.floor.push_back({image, t.x, t.y, false, false, 1});
        static std::unordered_map<uint32_t, Shines> objects;
        if (effectsEnabled() && (glowStrength() > 0 || lightFlickers() || sparksFly() || g_settings.relief || g_settings.smoothMotion)) collectObjects(&objects);
        for (const Drawn &d : sprites) {
            if (d.line >= 0) {
                g_scene.sprites.push_back(lineItem(d.line));
                continue;
            }
            const auto object = objects.find(d.address);
            const Shines shines = object == objects.end() ? Shines::kNot : object->second;
            const Kind kind = object == objects.end() ? kUnknown : shines != Shines::kNot ? kLamp : kPlain;
            if (auto image = spriteImage(g.device.Get(), d.address))
                g_scene.sprites.push_back({image, d.x, d.y, (d.flags & kMirrored) != 0, (d.flags & kFlipped) != 0, opacityOf(d.alpha), kind, nullptr,
                                             d.lies || (d.flags & kFlipped) ? -1.f - std::max(d.lift, 0) : float(std::max(d.lift, 0)),
                                             shines == Shines::kFire ? 1.f : shines == Shines::kTorch ? 0.3f : 0.f});
            else continue;
            // Things of the world never walk.
            if ((d.flags & kUpright) && object == objects.end()) g_scene.sprites.back().mover = moverOf(d, *g_scene.sprites.back().image, camera);
        }
        if (effectsEnabled() && shadowSoftness() > 0)
            for (const Drawn &d : shadows)
                if (auto image = spriteImage(g.device.Get(), d.address))
                    g_scene.shadows.push_back({image, d.x + d.lift / 4, d.y + d.lift / 2, d.lift, (d.flags & (d.flags & kIsShadow ? kUprightShadow : kUpright)) != 0,
                                               (d.flags & kMirrored) != 0, (d.flags & kFlipped) != 0});
        g_recorded = true;
    } catch (const std::bad_alloc &) { // this picture shows the original
        dropScene();
    }
}

void takeLines(const uint8_t *container) {
    g_lines.clear();
    g_takesLines = hdEnabled() && !g_settings.hdView ? field<const uint8_t *>(container, 0x18) : nullptr;
}

void endLines() { g_takesLines = nullptr; }

void linesInWorld(uint32_t target) { g_worldTarget = target; }

bool __cdecl takeGlowLine(int *a) {
    if (g_worldTarget) a[7] = int(g_worldTarget);
    // Lightning comes from functions in the sprite list, with a depth and the most distant first; the one running now is the next.
    // Magic fire is drawn later, on top of the finished world.
    const bool later = !g_takesLines;
    if (g_lines.size() >= 4096 || (later && !(g_worldTarget && g_recorded && hdEnabled() && !g_settings.hdView))) return false;
    const int next = later ? 0 : field<int>(g_takesLines, 0x98);
    const int depth = !later && next < field<int>(g_takesLines, 0x94) ? field<int>(field<const uint8_t *>(g_takesLines, 0x8c), next * 12) : INT_MIN + 1;
    try {
        g_lines.push_back({{a[0], a[2]}, {a[1], a[3]}, {a[5], a[6]}, depth, uint16_t(a[4])});
        if (later) g_scene.sprites.push_back(lineItem(int(g_lines.size()) - 1));
    } catch (const std::bad_alloc &) {
        return false;
    }
    return true;
}

void drawTakenLines(void *original, uint32_t target) {
    for (const GlowLine &l : g_lines)
        reinterpret_cast<void(__cdecl *)(int, int, int, int, int, int, int, uint32_t)>(original)(l.x[0], l.y[0], l.x[1], l.y[1], l.colour, l.width[0], l.width[1], target);
}

void noteInterface(const uint32_t *arguments, uint32_t caller) {
    if (!hdEnabled()) return;
    try {
        g_noted.push_back({arguments[0], int(arguments[1]), int(arguments[2]), int(arguments[3]), arguments[4], caller});
    } catch (const std::bad_alloc &) { // this one stays as the original drew it
    }
}

static void addInterfaceItem(uint32_t address, int x, int y, uint32_t flags, uint32_t caller, const RECT *clip) {
    const bool mirrored = (flags & kMirrored) != 0, flipped = (flags & kFlipped) != 0;
    ID3D11Device *device = g.device.Get();
    if (caller == kDrawsLetter || caller == kDrawsLine || caller == kDrawsCutTop || caller == kDrawsCutBottom ||
        caller == kLetterIntoWindow || caller == kLineIntoWindow || caller == kInputIntoWindow) {
        if (auto image = textImage(device, address)) {
            g_interfaceItems.push_back({image, x, y, mirrored, flipped, 1, kPlain, clip});
            return;
        }
    }
    for (const auto find : {&menuImages, &journalImages, &tradeImages}) {
        const auto &images = find(device, address);
        for (const auto &image : images) g_interfaceItems.push_back({image, x, y, false, false, 1, kPlain, clip});
        if (!images.empty()) return;
    }
    RECT rest;
    if (auto image = mirrored || flipped ? nullptr : uncutImage(device, address, &rest)) {
        OffsetRect(&rest, x, y);
        if (clip)
            rest = {std::max(rest.left, clip->left), std::max(rest.top, clip->top), std::min(rest.right, clip->right), std::min(rest.bottom, clip->bottom)};
        g_clips.push_back(rest);
        g_interfaceItems.push_back({image, x, y, false, false, 1, kPlain, &g_clips.back()});
        return;
    }
    if (auto image = spriteImage(device, address)) g_interfaceItems.push_back({image, x, y, mirrored, flipped, 1, kPlain, clip});
}

void recordInterface(SIZE picture) {
    if (!hdEnabled()) return;
    g_interfaceSize = picture;
    g_interfaceItems.clear();
    g_clips.clear();
    static std::vector<WindowPart> parts;
    // The original sorts by depth as well, the smallest one is on top.
    std::stable_sort(g_noted.begin(), g_noted.end(), [](const Noted &a, const Noted &b) { return a.depth > b.depth; });
    try {
        for (const Noted &n : g_noted) {
            addInterfaceItem(n.address, n.x, n.y, n.flags, n.caller, nullptr);
            if (n.caller != kShowsWindow && std::find(std::begin(kShowsList), std::end(kShowsList), n.caller) == std::end(kShowsList)) continue;
            // The picture of the window stays below its parts, for what is not known.
            parts.clear();
            const JournalWindow window = journalWindow(n.address);
            windowParts(window.image, &parts);
            for (const WindowPart &p : parts) {
                if (window.bar && p.image == window.bar) continue;      // its new stone is there already
                const int x = n.x + window.x;
                g_clips.push_back({x + p.clip.left, n.y + p.clip.top, x + p.clip.right, n.y + p.clip.bottom});
                addInterfaceItem(p.image, x + p.x, n.y + p.y, 0, p.caller, &g_clips.back());
            }
        }
    } catch (const std::bad_alloc &) {
        dropInterface();
    }
}

bool renderImage(ID3D11DeviceContext *context, const std::shared_ptr<HdImage> &image, SIZE size, double scale, std::vector<uint32_t> *pixels) {
    Target target;
    if (!g_started || !ensureTarget(target, size, DXGI_FORMAT_B8G8R8A8_UNORM) ||
        !uploadInstances(context, {hdInstance({image, 0, 0, false, false, 1}, 0)}))
        return false;
    const Painter paint{context, size};
    paint.start();
    paint.begin(target, nullptr, float(scale), 0, 0);
    const float nothing[4]{};
    context->ClearRenderTargetView(target.target.Get(), nothing);
    paint.items();
    context->OMSetBlendState(g.over.Get(), nullptr, 0xffffffff);
    context->PSSetShader(g.interfaceHd.Get(), nullptr, 0);
    context->PSSetShaderResources(0, 1, image->hd.GetAddressOf());
    context->DrawInstanced(4, 1, 0, 0);
    paint.finish();
    D3D11_TEXTURE2D_DESC d;
    target.texture->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> copy;
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(g.device->CreateTexture2D(&d, nullptr, &copy))) return false;
    context->CopyResource(copy.Get(), target.texture.Get());
    if (FAILED(context->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &m))) return false;
    pixels->resize(size_t(size.cx) * size.cy);
    for (LONG y = 0; y < size.cy; ++y)
        memcpy(pixels->data() + size_t(y) * size.cx, static_cast<const uint8_t *>(m.pData) + size_t(y) * m.RowPitch, size_t(size.cx) * 4);
    context->Unmap(copy.Get(), 0);
    return true;
}

ID3D11ShaderResourceView *drawHdInterface(ID3D11DeviceContext *context, ID3D11ShaderResourceView *original, SIZE size, SIZE output,
                                          const WorldPlacement &placement) {
    static bool failed = false;     // no memory for it: the interface stays as it is, and the log short
    if (g_interfaceItems.empty() || !hdEnabled() || failed || size.cx != g_interfaceSize.cx || size.cy != g_interfaceSize.cy) return nullptr;
    for (const Item &i : g_interfaceItems)
        if (i.image->layersReady.load(std::memory_order_acquire)) stackFigure(context, *i.image);

    static std::vector<Instance> instances;     // all originals, then all in HD where available
    static std::vector<ID3D11ShaderResourceView *> views;
    static std::vector<ID3D11PixelShader *> shaders;
    instances.clear();
    views.clear();
    shaders.clear();
    for (const Item &i : g_interfaceItems) {
        instances.push_back(originalInstance(i, 0));
        cut(instances.back(), i.clip);
        views.push_back(i.image->original.Get());
        shaders.push_back(g.originalPixel.Get());
    }
    bool any = false;
    for (const Item &i : g_interfaceItems) {
        const bool ready = i.image->ready.load(std::memory_order_acquire);
        any |= ready;
        instances.push_back(ready ? hdInstance(i, 0) : originalInstance(i, 0));
        cut(instances.back(), i.clip);
        views.push_back(ready ? i.image->hd.Get() : i.image->original.Get());
        shaders.push_back(!ready ? g.interfaceSharp.Get() : i.image->figure ? g.interfaceFigure.Get() : g.interfaceHd.Get());
    }
    if (!any) return nullptr;
    failed = !ensureTarget(g.interfacePlain, size, DXGI_FORMAT_R8G8B8A8_UNORM) ||
             !ensureTarget(g.interfaceImages, output, DXGI_FORMAT_R8G8B8A8_UNORM) ||
             !ensureTarget(g.interfacePicture, output, DXGI_FORMAT_R8G8B8A8_UNORM);
    if (failed || !uploadInstances(context, instances)) return nullptr;

    const Painter paint{context, size};
    paint.start();
    const float black[4]{};
    auto draw = [&](size_t first, size_t last) {
        paint.items();
        context->OMSetBlendState(g.over.Get(), nullptr, 0xffffffff);
        for (size_t i = first; i < last; ++i) {
            context->PSSetShader(shaders[i], nullptr, 0);
            context->PSSetShaderResources(0, 1, &views[i]);
            context->DrawInstanced(4, 1, 0, static_cast<UINT>(i));
        }
    };
    paint.begin(g.interfacePlain, nullptr, 1, 0, 0);
    context->ClearRenderTargetView(g.interfacePlain.target.Get(), black);
    draw(0, g_interfaceItems.size());
    paint.begin(g.interfaceImages, nullptr, placement.scale, placement.left, placement.top);
    context->ClearRenderTargetView(g.interfaceImages.target.Get(), black);
    draw(g_interfaceItems.size(), instances.size());
    paint.begin(g.interfacePicture, nullptr, placement.scale, placement.left, placement.top);
    ID3D11ShaderResourceView *sources[] = {original, g.interfacePlain.view.Get(), nullptr, g.interfaceImages.view.Get()};
    context->PSSetShaderResources(0, 4, sources);
    paint.whole(g.interfacePixel.Get());
    paint.finish();
    return g.interfacePicture.view.Get();
}

ID3D11ShaderResourceView *drawHdWorld(ID3D11DeviceContext *context, ID3D11ShaderResourceView *original, SIZE world, SIZE output,
                                      const WorldPlacement &place) {
    if (!g_recorded || !hdEnabled()) return nullptr;
    if (!ensureTargets(world, output)) {
        logLine("no HD from now on");
        g_started = false;
        return nullptr;
    }

    for (const Item &i : g_scene.sprites)
        if (i.image->layersReady.load(std::memory_order_acquire)) stackFigure(context, *i.image);

    // On the way between two ticks everything lies where the camera has got to.
    const float left = motionLeft();
    WorldPlacement placement = place;
    placement.left -= cameraBack().x * left * place.scale;
    placement.top -= cameraBack().y * left * place.scale;
    auto onItsWay = [&](Instance i, const Item &item) {
        if (item.mover < 0 || left <= 0) return i;
        const Mover &m = movers()[item.mover];
        i.shift[0] = m.backX * left;
        i.shift[1] = m.backY * left;
        for (int k = 0; k < 4; ++k) i.place[k] += i.shift[k & 1];
        return i;
    };

    // First the originals, then the additions to the floor, then the sprites in HD where available.
    static std::vector<Instance> instances;
    static std::vector<ID3D11ShaderResourceView *> views;
    static std::vector<ID3D11PixelShader *> hd;
    instances.clear();
    views.clear();
    hd.clear();
    for (const Item &i : g_scene.floor) {
        instances.push_back(originalInstance(i, 0));
        views.push_back(i.image->original.Get());
    }
    int id = 0;
    for (const Item &i : g_scene.sprites) {
        ++id;
        instances.push_back(i.line >= 0 ? Instance{} : originalInstance(i, id));    // the original did not draw the lines here
        views.push_back(i.image->original.Get());
    }
    const size_t additions = instances.size();
    for (const Item &i : g_scene.floor) {
        if (!i.image->ready.load(std::memory_order_acquire)) continue;
        instances.push_back(hdInstance(i, 0));
        views.push_back(i.image->hd.Get());
    }
    const size_t enlarged = instances.size();
    id = 0;
    for (const Item &i : g_scene.sprites) {
        if (i.line >= 0) {
            instances.push_back(lineInstance(g_lines[i.line], ++id));
            views.push_back(nullptr);
            hd.push_back(g.linePixel.Get());
            continue;
        }
        const bool ready = i.image->ready.load(std::memory_order_acquire);
        instances.push_back(onItsWay(ready ? hdInstance(i, ++id) : originalInstance(i, ++id), i));
        views.push_back(ready ? i.image->hd.Get() : i.image->original.Get());
        hd.push_back(!ready ? g.sharpPixel.Get() : i.image->figure ? g.figurePixel.Get() : g.hdPixel.Get());
    }
    const size_t shadowed = instances.size();
    for (const Shadow &s : g_scene.shadows) {
        Instance i = originalInstance({s.image, s.x, s.y, s.mirrored, s.flipped, 0}, 0);
        const float height = float(s.image->height);
        if (s.upright) {
            i.place[1] += std::floor(height / 2);
            i.opacity = height / 4;
        }
        i.id = s.lift + (s.upright ? height : 0);
        i.kind = float(s.lift);
        instances.push_back(i);
        views.push_back(s.image->original.Get());
    }
    const size_t lamps = instances.size();
    if (effectsEnabled() && (lightFlickers() || sparksFly())) followLamps();
    if (effectsEnabled() && lightFlickers() && !g_settings.hdView) {
        for (const Lamp &l : g_lamps) {
            instances.push_back(flickerInstance(l));
            views.push_back(nullptr);
        }
    }
    const size_t fires = instances.size();
    size_t walkers = 0;
    if (left > 0)
        for (const Mover &m : movers()) {
            if (!m.backX && !m.backY) continue;
            const float x = float(m.x - g_scene.camera.x), y = float(m.y - g_scene.camera.y);
            if (x < -200 || y < -200 || x > world.cx + 200 || y > world.cy + 200) continue;
            instances.push_back({{x - 90, y - 110, x + 130, y + 70}, {0, 0, 1, 1}, {m.backX * left, m.backY * left}, 1, 0, 0});
            views.push_back(nullptr);
            ++walkers;
        }
    const size_t flying = instances.size();
    if (effectsEnabled() && sparksFly() && !g_settings.hdView)
        for (const Lamp &l : g_lamps) {
            if (l.sparks <= 0) continue;
            instances.push_back(sparkInstance(l));
            views.push_back(nullptr);
        }
    if (instances.empty()) return nullptr;
    if (!uploadInstances(context, instances)) return nullptr;

    const Painter paint{context, world};
    auto begin = [&](const Target &first, const Target *second, float scale, float left, float top) { paint.begin(first, second, scale, left, top); };
    auto items = [&] { paint.items(); };
    auto whole = [&](ID3D11PixelShader *shader, ID3D11BlendState *blend = nullptr) { paint.whole(shader, blend); };
    auto draw = [&](size_t i) {
        context->PSSetShaderResources(0, 1, &views[i]);
        context->DrawInstanced(4, 1, 0, static_cast<UINT>(i));
    };
    paint.start();

    // 1. The pictures of the original at its size, without light.
    const float black[4]{};
    begin(g.plain, &g.plainIds, 1, 0, 0);
    context->ClearRenderTargetView(g.plain.target.Get(), black);
    context->ClearRenderTargetView(g.plainIds.target.Get(), black);
    items();
    context->OMSetBlendState(g.over.Get(), nullptr, 0xffffffff);
    context->PSSetShader(g.originalPixel.Get(), nullptr, 0);
    for (size_t i = 0; i < g_scene.floor.size(); ++i) draw(i);
    context->CopyResource(g.floor.texture.Get(), g.plain.texture.Get());
    for (size_t i = g_scene.floor.size(); i < additions; ++i) draw(i);

    gpuStep(context, "original images");

    // 2. What light, shadows and effects make of it.
    begin(g.light, &g.added, 1, 0, 0);
    ID3D11ShaderResourceView *compared[] = {original, g.plain.view.Get(), g.plainIds.view.Get()};
    context->PSSetShaderResources(0, 3, compared);
    whole(g.lightPixel.Get());
    begin(g.floorLit, &g.floorPlain, 1, 0, 0);
    ID3D11ShaderResourceView *results[] = {g.light.view.Get(), g.plain.view.Get(), g.added.view.Get()};
    context->PSSetShaderResources(8, 3, results);
    whole(g.floorLightPixel.Get());
    const Target *floorLit = &g.floorLit, *floorPlain = &g.floorPlain;
    if (effectsEnabled() && !g_noWeather) {
        g_noWeather = !ensureTarget(g.air, {(world.cx + 7) / 8, (world.cy + 7) / 8}, DXGI_FORMAT_R16G16B16A16_FLOAT);
        if (!g_noWeather) {
            begin(g.air, nullptr, 1, 0, 0);
            context->PSSetShaderResources(8, 3, results);
            whole(g.airPixel.Get());
        }
    }
    gpuStep(context, "compare");
    static bool withoutFlicker = false;
    const bool flickers = fires > lamps && !withoutFlicker && !(withoutFlicker = !ensureFlicker(world));
    if (flickers) {
        begin(g.flicker, nullptr, 0.5f, 0, 0);
        context->ClearRenderTargetView(g.flicker.target.Get(), black);
        items();
        context->PSSetShader(g.flickerPixel.Get(), nullptr, 0);
        context->OMSetBlendState(g.add.Get(), nullptr, 0xffffffff);
        for (size_t i = lamps; i < fires; ++i) draw(i);
        begin(g.flickerGainMap, nullptr, 1, 0, 0);
        context->PSSetShaderResources(8, 3, results);
        context->PSSetShaderResources(0, 1, g.flicker.view.GetAddressOf());
        whole(g.flickerGain.Get());
        gpuStep(context, "flicker");
    }
    static bool withoutShadows = false;     // no memory for it: the shadows stay hard, and the log short
    if (lamps > shadowed && !withoutShadows && !(withoutShadows = !ensureShadows(world))) {
        begin(g.shadows, nullptr, 1, 0, 0);
        context->ClearRenderTargetView(g.shadows.target.Get(), black);
        items();
        context->VSSetShader(g.shadowVertex.Get(), nullptr, 0);
        context->PSSetShader(g.shadowPixel.Get(), nullptr, 0);
        context->OMSetBlendState(g.highest.Get(), nullptr, 0xffffffff);
        for (size_t i = shadowed; i < lamps; ++i) draw(i);
        auto collect = [&](const Target &to, const Target &from, float across, float down) {
            begin(to, nullptr, 1, 0, 0);
            const Constants c{{}, {across, down}, {float(world.cx), float(world.cy)}};
            context->UpdateSubresource(g.constants.Get(), 0, nullptr, &c, 0, 0);
            context->PSSetShaderResources(0, 1, from.view.GetAddressOf());
            whole(g.shadowNear.Get());
        };
        collect(g.shadowsAcross, g.shadows, 1, 0);
        collect(g.shadowsNear, g.shadowsAcross, 0, 1);
        begin(g.softLit, &g.softPlain, 1, 0, 0);
        ID3D11ShaderResourceView *hard[] = {g.shadowsNear.view.Get(), nullptr, nullptr, g.floorLit.view.Get(), g.floorPlain.view.Get()};
        context->PSSetShaderResources(0, 5, hard);
        whole(g.softShadowPixel.Get());
        floorLit = &g.softLit;
        floorPlain = &g.softPlain;
        gpuStep(context, "shadows");
    }

    static bool withoutWarp = false;
    const bool warped = walkers && !withoutWarp && !(withoutWarp = !ensureTarget(g.warp, {(world.cx + 3) / 4, (world.cy + 3) / 4}, DXGI_FORMAT_R16G16B16A16_FLOAT));
    if (warped) {
        begin(g.warp, nullptr, 0.25f, 0, 0);
        context->ClearRenderTargetView(g.warp.target.Get(), black);
        items();
        context->PSSetShader(g.warpPixel.Get(), nullptr, 0);
        context->OMSetBlendState(g.over.Get(), nullptr, 0xffffffff);
        for (size_t i = fires; i < flying; ++i) draw(i);
    }

    // 3. The floor in HD, then with its light.
    begin(g.ground, nullptr, placement.scale, placement.left, placement.top);
    context->PSSetShaderResources(0, 1, g.floor.view.GetAddressOf());
    whole(g.floorPixel.Get());
    items();
    context->OMSetBlendState(g.add.Get(), nullptr, 0xffffffff);
    context->PSSetShader(g.floorDetail.Get(), nullptr, 0);
    for (size_t i = additions; i < enlarged; ++i) draw(i);
    gpuStep(context, "floor");
    begin(g.picture, nullptr, placement.scale, placement.left, placement.top);
    ID3D11ShaderResourceView *light[] = {g.light.view.Get(), g.plain.view.Get(), g.added.view.Get()};
    context->PSSetShaderResources(8, 3, light);
    context->PSSetShaderResources(0, 1, g.ground.view.GetAddressOf());
    context->PSSetShaderResources(11, 1, g.air.view.GetAddressOf());
    ID3D11ShaderResourceView *ofFloor[] = {floorLit->view.Get(), floorPlain->view.Get(), warped ? g.warp.view.Get() : nullptr};
    context->PSSetShaderResources(3, 3, ofFloor);
    whole(g.groundPixel.Get());

    gpuStep(context, "light of the floor");

    // 4. The sprites on top, each with its own light.
    items();
    context->OMSetBlendState(g.over.Get(), nullptr, 0xffffffff);
    for (size_t i = enlarged; i < shadowed; ++i) {
        context->PSSetShader(hd[i - enlarged], nullptr, 0);
        draw(i);
    }

    gpuStep(context, "sprites");

    const bool foggy = g_fog.columns && !g_settings.hdView &&
                       std::any_of(g_fog.density.begin(), g_fog.density.begin() + g_fog.columns * g_fog.rows, [](float d) { return d > 0; });
    const bool rains = g_rain > 0 && g_settings.rainStrength > 0 && !g_settings.hdView;
    bool ponds = !g_water.empty() && !g_settings.hdView && !g_noWater;
    if (ponds && (!ensureNoise() || !ensureTarget(g.water, g_tilesSize, DXGI_FORMAT_R32_FLOAT) || !ensureTarget(g.before, output, DXGI_FORMAT_R16G16B16A16_FLOAT))) {
        g_noWater = true;
        ponds = false;
    }
    const bool mood = (g_mood[0] != 1 || g_mood[1] != 1 || g_mood[2] != 1) && !g_settings.hdView;
    if (foggy || rains || ponds || mood)
        g_noWeather = g_noWeather ||
                      (foggy && (!ensureNoise() || !ensureTarget(g.fogDensity, {g_fog.columns, g_fog.rows}, DXGI_FORMAT_R32_FLOAT))) ||
                      (!g_indoors.empty() && !ensureTarget(g.indoors, g_tilesSize, DXGI_FORMAT_R32_FLOAT));
    if (ponds && !g_noWeather) {
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(g.before.texture.Get(), g.picture.texture.Get());
        begin(g.picture, nullptr, placement.scale, placement.left, placement.top);
        context->UpdateSubresource(g.water.texture.Get(), 0, nullptr, g_water.data(), g_tilesSize.cx * sizeof(float), 0);
        ID3D11ShaderResourceView *sources[] = {g.plainIds.view.Get(), g.noise.Get(), nullptr, g.water.view.Get(), g.air.view.Get(), g.before.view.Get(), g.floor.view.Get()};
        context->PSSetShaderResources(0, 7, sources);
        context->PSSetSamplers(2, 1, g.repeated.GetAddressOf());
        whole(g.waterPixel.Get(), g.over.Get());
        gpuStep(context, "water");
    }
    if (foggy && !g_noWeather) {
        begin(g.picture, nullptr, placement.scale, placement.left, placement.top);
        context->UpdateSubresource(g.fogDensity.texture.Get(), 0, nullptr, g_fog.density.data(), g_fog.columns * sizeof(float), 0);
        ID3D11ShaderResourceView *sources[] = {g.plainIds.view.Get(), g.noise.Get(), nullptr, g.fogDensity.view.Get(), g.air.view.Get()};
        context->PSSetShaderResources(0, 5, sources);
        context->PSSetSamplers(2, 1, g.repeated.GetAddressOf());
        whole(g.fogPixel.Get(), g.over.Get());
        gpuStep(context, "fog");
    }
    if (rains && !g_noWeather) {
        begin(g.picture, nullptr, placement.scale, placement.left, placement.top);
        if (!g_indoors.empty()) context->UpdateSubresource(g.indoors.texture.Get(), 0, nullptr, g_indoors.data(), g_tilesSize.cx * sizeof(float), 0);
        ID3D11ShaderResourceView *sources[] = {g.plainIds.view.Get(), nullptr, nullptr, g_indoors.empty() ? nullptr : g.indoors.view.Get(), g.air.view.Get()};
        context->PSSetShaderResources(0, 5, sources);
        whole(g.rainPixel.Get(), g.over.Get());
        gpuStep(context, "rain");
    }

    if (instances.size() > flying) {
        begin(g.picture, nullptr, placement.scale, placement.left, placement.top);
        items();
        context->OMSetBlendState(g.add.Get(), nullptr, 0xffffffff);
        context->PSSetShader(g.sparkPixel.Get(), nullptr, 0);
        for (size_t i = flying; i < instances.size(); ++i) draw(i);
        gpuStep(context, "sparks");
    }

    // 5. Light around fire and magic.
    static bool failed = false;     // no memory for it: the picture stays without, and the log short
    const bool wanted = effectsEnabled() && glowStrength() > 0 && !g_settings.hdView && !failed;
    if (wanted) failed = !ensureGlow(world);
    if (wanted && !failed) {
        auto step = [&](const Target &to, const Target &from, bool onTop) {
            begin(to, nullptr, 1, 0, 0);
            const Constants c{{}, {}, {float(to.size.cx), float(to.size.cy)}};
            context->UpdateSubresource(g.constants.Get(), 0, nullptr, &c, 0, 0);
            context->PSSetShaderResources(0, 1, from.view.GetAddressOf());
            whole(g.glowStep.Get(), onTop ? g.add.Get() : nullptr);
        };
        begin(g.glow[0], nullptr, 1, 0, 0);
        ID3D11ShaderResourceView *sources[] = {original, g.added.view.Get(), g.plainIds.view.Get()};
        context->PSSetShaderResources(0, 3, sources);
        whole(g.glowSource.Get());
        if (std::any_of(g_scene.sprites.begin(), g_scene.sprites.end(), [](const Item &i) { return i.line >= 0; })) {
            begin(g.glow[0], nullptr, 0.5f, 0, 0);
            ID3D11ShaderResourceView *behind[] = {original, g.plainIds.view.Get()};
            context->PSSetShaderResources(1, 2, behind);
            items();
            context->OMSetBlendState(g.add.Get(), nullptr, 0xffffffff);
            context->PSSetShader(g.lineGlow.Get(), nullptr, 0);
            for (size_t i = enlarged; i < shadowed; ++i)
                if (g_scene.sprites[i - enlarged].line >= 0) draw(i);
        }
        static POINT camera{};
        static ULONGLONG last = 0;
        const ULONGLONG now = GetTickCount64();
        const float moved[] = {float(g_scene.camera.x - camera.x) / world.cx, float(g_scene.camera.y - camera.y) / world.cy};
        if (now - last < 500) {     // otherwise there is nothing to follow
            begin(g.calm[0], nullptr, 1, 0, 0);
            const Constants c{{moved[0], moved[1]}, {1 - std::exp(-float(now - last) / kCalmTime)},
                              {float(g.calm[0].size.cx), float(g.calm[0].size.cy)}};
            context->UpdateSubresource(g.constants.Get(), 0, nullptr, &c, 0, 0);
            ID3D11ShaderResourceView *kept[] = {g.glow[0].view.Get(), g.calm[1].view.Get(), nullptr, g.glow[kFarGlow].view.Get()};
            context->PSSetShaderResources(0, 4, kept);
            whole(g.glowCalm.Get());
            context->OMSetRenderTargets(0, nullptr, nullptr);
            context->CopyResource(g.glow[0].texture.Get(), g.calm[0].texture.Get());
        } else {
            context->OMSetRenderTargets(0, nullptr, nullptr);
            context->CopyResource(g.calm[0].texture.Get(), g.glow[0].texture.Get());
        }
        std::swap(g.calm[0], g.calm[1]);
        camera = g_scene.camera;
        last = now;
        for (int i = 1; i < kGlowSteps; ++i) step(g.glow[i], g.glow[i - 1], false);
        for (int i = kGlowSteps - 1; i > 0; --i) step(g.glow[i - 1], g.glow[i], true);
        begin(g.picture, nullptr, placement.scale, placement.left, placement.top);
        ID3D11ShaderResourceView *glow[] = {g.glow[0].view.Get(), g.glow[kFarGlow].view.Get(), nullptr, original};
        context->PSSetShaderResources(0, 4, glow);
        whole(g.glowPixel.Get(), g.shine.Get());
    }

    gpuStep(context, "glow");
    if (mood && !g_noWeather) {
        begin(g.picture, nullptr, placement.scale, placement.left, placement.top);
        context->PSSetShaderResources(4, 1, g.air.view.GetAddressOf());
        whole(g.moodPixel.Get(), g.shine.Get());
        gpuStep(context, "mood");
    }
    if (flickers) {
        begin(g.picture, nullptr, placement.scale, placement.left, placement.top);
        context->PSSetShaderResources(0, 1, g.flickerGainMap.view.GetAddressOf());
        whole(g.flickerApply.Get(), g.shine.Get());
        gpuStep(context, "flicker");
    }
    paint.finish();
    return g.picture.view.Get();
}
