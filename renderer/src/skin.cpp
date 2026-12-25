#include "skin.h"
#include "hd_images.h"
#include "hd_world.h"
#include "settings.h"
#include "text_images.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>

namespace {

constexpr int kBank = 8;

ID3D11Device *g_device = nullptr;
ID3D11DeviceContext *g_context = nullptr;
std::map<std::pair<int, int>, SkinImage> g_images;     // by number and height
bool g_failed = false;                                 // the plain windows have to do

// --- letters: docs/original-engine.md, fonts ----------------------------------------------------------------------------------

struct Letter {
    int x = 0, y = 0, advance = 0, width = 0, height = 0;   // pixels of the game
    std::vector<uint32_t> large;                            // kTextScale times as large, with a margin
    std::vector<std::pair<double, SkinImage>> ready;        // by scale
};
struct Font {
    bool read = false;
    Letter letters[256];
    bool usable() const { return letters['H'].advance > 0; }
};
constexpr int kFonts = 4;
Font g_fonts[kFonts];
const char *const kFontFiles[kFonts] = {"fonts\\fontn1.fnt", "fonts\\fontgo1.fnt", "fonts\\fontgra1.fnt", "fonts\\fontn1.fnt"};

template <class T> bool take(const std::vector<uint8_t> &data, size_t at, T *value) {
    if (at > data.size() || data.size() - at < sizeof *value) return false;
    memcpy(value, data.data() + at, sizeof *value);
    return true;
}

// A sprite: size at +8, then for every row the number of runs, the distance of its pixels, start and length of each run.
bool readLetter(const std::vector<uint8_t> &data, size_t at, Letter *letter) {
    int32_t x, y, advance;
    uint32_t mark, pixels;
    int16_t width, height;
    if (!take(data, at, &mark) || mark != 0x98765432 || !take(data, at + 8, &x) || !take(data, at + 12, &y) || !take(data, at + 16, &advance)) return false;
    const size_t sprite = at + 22;
    if (!take(data, sprite + 4, &pixels) || !take(data, sprite + 8, &width) || !take(data, sprite + 10, &height)) return false;
    if (width <= 0 || height <= 0 || width > 100 || height > 100 || advance < 0 || advance > 100) return false;
    std::vector<uint32_t> image(size_t(width) * height);
    size_t row = sprite + 12;
    for (int line = 0; line < height; ++line) {
        int16_t runs;
        uint32_t distance;
        if (!take(data, row, &runs) || !take(data, row + 2, &distance)) return false;
        row += 6;
        size_t from = sprite + pixels + distance;
        for (int run = 0; run < runs; ++run, row += 4) {
            int16_t start, length;
            if (!take(data, row, &start) || !take(data, row + 2, &length) || start < 0 || length < 0 || start + length > width) return false;
            for (int i = 0; i < length; ++i, from += 2) {
                uint16_t p;
                if (!take(data, from, &p)) return false;
                const uint32_t r = p >> 11, g = p >> 5 & 63, b = p & 31;
                image[size_t(line) * width + start + i] = 0xff000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2);
            }
        }
        row += 2;
    }
    letter->x = x;
    letter->y = y;
    letter->advance = advance;
    letter->width = width;
    letter->height = height;
    letter->large = smoothText(image, width, height);
    return true;
}

void readFont(Font &font, const char *name) {
    font.read = true;
    FILE *file = fopen(besideDll(name).c_str(), "rb");
    if (!file) return;
    std::vector<uint8_t> data(1 << 20);
    data.resize(fread(data.data(), 1, data.size(), file));
    fclose(file);
    if (data.size() < 0x416 || memcmp(data.data(), "ML_FONT_01", 10)) return;
    for (int c = 0; c < 256; ++c) {
        uint32_t offset;
        if (take(data, 0x16 + size_t(c) * 4, &offset) && offset) readLetter(data, 0x16 + size_t(offset), &font.letters[c]);
    }
}

Font &fontOf(SkinFont which) {
    Font &font = g_fonts[which];
    if (font.read) return font;
    readFont(font, kFontFiles[which]);
    if (which != kFontButton) return font;
    // Dark without an outline, for the light stone of the buttons. The font has white letters with a black outline.
    for (Letter &letter : font.letters)
        for (uint32_t &p : letter.large) {
            const uint32_t green = p >> 8 & 255, core = std::min(255u, (green > 40 ? green - 40 : 0) * 255 / 100);   // the plus is grey
            p = core << 24 | (18 * core / 255) << 16 | (26 * core / 255) << 8 | (34 * core / 255);
        }
    return font;
}

// The letter in the wanted size, by averaging what falls into each pixel.
const SkinImage &letterImage(Letter &letter, double scale) {
    for (const auto &[known, image] : letter.ready)
        if (known == scale) return image;
    if (letter.ready.size() >= 12) letter.ready.clear();
    const int fromWidth = (letter.width + 2 * kTextMargin) * kTextScale, fromHeight = (letter.height + 2 * kTextMargin) * kTextScale;
    const double step = kTextScale / scale;
    SkinImage &to = letter.ready.emplace_back(scale, SkinImage{}).second;
    to.width = std::max(1, static_cast<int>(std::ceil(fromWidth / step)));
    to.height = std::max(1, static_cast<int>(std::ceil(fromHeight / step)));
    to.pixels.assign(size_t(to.width) * to.height, 0);
    constexpr int kSamples = 4;
    for (int y = 0; y < to.height; ++y)
        for (int x = 0; x < to.width; ++x) {
            uint32_t sum[4]{};
            for (int sy = 0; sy < kSamples; ++sy)
                for (int sx = 0; sx < kSamples; ++sx) {
                    const int fromX = static_cast<int>((x + (sx + 0.5) / kSamples) * step), fromY = static_cast<int>((y + (sy + 0.5) / kSamples) * step);
                    if (fromX >= fromWidth || fromY >= fromHeight) continue;
                    const uint32_t p = letter.large[size_t(fromY) * fromWidth + fromX];
                    for (int c = 0; c < 4; ++c) sum[c] += p >> 8 * c & 255;
                }
            constexpr uint32_t all = kSamples * kSamples;
            to.pixels[size_t(y) * to.width + x] = sum[3] / all << 24 | sum[0] / all << 16 | sum[1] / all << 8 | sum[2] / all;
        }
    return to;
}

std::string gameText(const wchar_t *text) {
    std::wstring plain;
    for (; *text; ++text) {
        if (*text == L'−') plain += L'-';
        else if (*text == L'|') plain += L'_';     // the fonts have no such letter
        else if (*text == L'…') plain += L"...";
        else plain += *text;
    }
    std::string out(plain.size(), ' ');
    WideCharToMultiByte(1252, 0, plain.data(), static_cast<int>(plain.size()), out.data(), static_cast<int>(out.size()), "?", nullptr);
    return out;
}

} // namespace

void startSkin(ID3D11Device *device, ID3D11DeviceContext *context) {
    g_device = device;
    g_context = context;
    g_failed = false;
}

void stopSkin() {
    g_device = nullptr;
    g_context = nullptr;
    g_images.clear();
}

const SkinImage *skinImage(SkinPart part, double scale) {
    if (!g_device) return nullptr;
    const std::pair<int, int> key{part, static_cast<int>(std::lround(scale * 1000))};
    if (const auto found = g_images.find(key); found != g_images.end()) return found->second.width ? &found->second : nullptr;
    if (g_images.size() > 40) g_images.clear();     // sizes of an earlier window
    SkinImage &to = g_images[key];
    const auto image = packImage(g_device, kBank, part);
    // Another picture with this number would not fit the places in drawSkinWindow.
    g_failed |= !image || (part == kSkinWindow && (image->width != 224 || image->height != 367));
    if (g_failed) return nullptr;
    const int width = static_cast<int>(std::lround(image->width * scale)), height = static_cast<int>(std::lround(image->height * scale));
    if (!renderImage(g_context, image, {width, height}, scale, &to.pixels)) {
        g_failed = true;
        return nullptr;
    }
    to.width = width;
    to.height = height;
    return &to;
}

bool skinAvailable() {
    if (!g_device || g_failed || !hdAvailable() || !hasPackImage(kBank, kSkinWindow)) return false;
    for (const int part : {kSkinButton, kSkinButtonHot, kSkinGroove, kSkinCloseHot, kSkinCursor})
        if (!hasPackImage(kBank, part)) return false;
    for (int i = 0; i < kFonts; ++i)
        if (!fontOf(SkinFont(i)).usable()) return false;
    return true;
}

void drawSkin(const Canvas &to, const SkinImage &image, const RECT &from, int x, int y) {
    const int left = std::max<int>({0, from.left, from.left - x}), right = std::min<int>({image.width, from.right, from.left + to.width - x});
    const int top = std::max<int>({0, from.top, from.top - y}), bottom = std::min<int>({image.height, from.bottom, from.top + to.height - y});
    for (int row = top; row < bottom; ++row) {
        const uint32_t *in = image.pixels.data() + size_t(row) * image.width;
        uint32_t *out = to.pixels + ptrdiff_t(row - from.top + y) * to.width + x - from.left;
        for (int i = left; i < right; ++i) {
            const uint32_t p = in[i], open = 255 - (p >> 24), below = out[i];
            uint32_t mixed = 0xff000000u;
            for (int shift = 0; shift < 24; shift += 8)
                mixed |= std::min(255u, (p >> shift & 255) + ((below >> shift & 255) * open + 127) / 255) << shift;
            out[i] = mixed;
        }
    }
}

// Fills a width with a strip of the image, every second one mirrored, so that the ends meet.
static void repeatAcross(const Canvas &to, const SkinImage &image, RECT strip, int x, int y, int width) {
    const int length = strip.right - strip.left;
    for (int done = 0; done < width && length > 0; ++done) {
        const int step = done % (2 * length), at = strip.left + (step < length ? step : 2 * length - 1 - step);
        drawSkin(to, image, {at, strip.top, at + 1, strip.bottom}, x + done, y);
    }
}

static void repeatDown(const Canvas &to, const SkinImage &image, RECT strip, int x, int y, int height) {
    const int length = strip.bottom - strip.top;
    for (int done = 0; done < height && length > 0; ++done) {
        const int step = done % (2 * length), at = strip.top + (step < length ? step : 2 * length - 1 - step);
        drawSkin(to, image, {strip.left, at, strip.right, at + 1}, x, y + done);
    }
}

void drawSkinWide(const Canvas &to, const SkinImage &image, int x, int y, int width) {
    const int end = std::min(width / 2, image.width * 2 / 5), other = std::min(width - end, end);
    drawSkin(to, image, {0, 0, end, image.height}, x, y);
    drawSkin(to, image, {image.width - other, 0, image.width, image.height}, x + width - other, y);
    repeatAcross(to, image, {end, 0, image.width - other, image.height}, x + end, y, width - end - other);
}

bool drawSkinWindow(const Canvas &to, double scale) {
    const SkinImage *image = skinImage(kSkinWindow, scale);
    if (!image) return false;
    // Places in the image of the game: the corners with their ornaments and the button in the middle at the bottom stay as they are.
    auto px = [scale](int value) { return static_cast<int>(std::lround(value * scale)); };
    const int side = px(75), top = px(108), bottom = px(130), fromRight = image->width - side, fromBottom = image->height - bottom;
    const int width = to.width, height = to.height, across = width - 2 * side, down = height - top - bottom;
    const RECT middle{side, 0, fromRight, image->height};
    // Inner area first, its stone has no pattern that would show the seams.
    for (int y = top; y < height - bottom; y += fromBottom - top) {
        const int part = std::min(fromBottom - top, height - bottom - y);
        repeatAcross(to, *image, {middle.left, top, middle.right, top + part}, side, y, across);
    }
    repeatDown(to, *image, {0, top, side, fromBottom}, 0, top, down);
    repeatDown(to, *image, {fromRight, top, image->width, fromBottom}, width - side, top, down);
    drawSkin(to, *image, {0, 0, side, top}, 0, 0);
    drawSkin(to, *image, {fromRight, 0, image->width, top}, width - side, 0);
    drawSkin(to, *image, {0, fromBottom, side, image->height}, 0, height - bottom);
    drawSkin(to, *image, {fromRight, fromBottom, image->width, image->height}, width - side, height - bottom);
    repeatAcross(to, *image, {middle.left, 0, middle.right, top}, side, 0, across);
    // At the bottom the middle once, and what is left and right of the button beside it.
    const int once = fromRight - side, start = (width - once) / 2, strip = px(6);
    repeatAcross(to, *image, {side, fromBottom, side + strip, image->height}, side, height - bottom, start - side);
    repeatAcross(to, *image, {fromRight - strip, fromBottom, fromRight, image->height}, start + once, height - bottom, width - side - start - once);
    drawSkin(to, *image, {side, fromBottom, fromRight, image->height}, start, height - bottom);
    return true;
}

void drawSkinText(const Canvas &to, SkinFont which, const wchar_t *text, const RECT &place, double size, UINT align) {
    Font &font = fontOf(which);
    if (!font.usable()) return;
    constexpr int kSpace = 5;
    const std::string line = gameText(text);
    int length = 0;
    for (const char c : line) {
        const Letter &letter = font.letters[static_cast<uint8_t>(c)];
        length += letter.advance ? letter.advance : kSpace;
    }
    const Letter &capital = font.letters['H'];
    double scale = size / capital.height;
    if (length * scale > place.right - place.left) scale = double(place.right - place.left) / length;
    const double free = place.right - place.left - length * scale;
    double x = place.left + (align & DT_CENTER ? free / 2 : align & DT_RIGHT ? free : 0);
    const double top = (place.top + place.bottom - capital.height * scale) / 2 + capital.y * scale;
    for (const char c : line) {
        Letter &letter = font.letters[static_cast<uint8_t>(c)];
        if (letter.advance && c != ' ') {
            const SkinImage &image = letterImage(letter, scale);
            drawSkin(to, image, {0, 0, image.width, image.height}, static_cast<int>(std::lround(x + (letter.x - kTextMargin) * scale)),
                     static_cast<int>(std::lround(top - (letter.y + kTextMargin) * scale)));
        }
        x += (letter.advance ? letter.advance : kSpace) * scale;
    }
}
