#include "journal.h"
#include "hd_images.h"
#include "main_menu.h"
#include "pictures.h"
#include "presenter.h"
#include "resource.h"
#include "settings.h"
#include "window_parts.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <new>
#include <utility>

namespace {

// The pages and the bars of the map in bank 12, for 1024, 800 and 640 pixels. `row`: where their mask begins in journal-masks.png, `sum`: how they are
// recognised. The table comes from tools/textures/journal.py mask.
struct Page { int number, width, height, row; uint64_t sum; };
constexpr int kBank = 12, kBars = 3;           // the first one of the bars
constexpr Page kPages[] = {{0, 1024, 768, 0, 0x25cb92e5a37b464d},       {1, 800, 600, 768, 0x470c8865f585fa8e},     {2, 640, 480, 1368, 0x11b3a05baec1f781},
                           {1381, 1024, 100, 1848, 0x6e0945a8f7a0c0bd}, {1382, 800, 86, 1948, 0x1a7445bbf5459d0d}, {1383, 640, 69, 2034, 0xc4fa4149a77bfaf8}};
constexpr int kMaskWidth = 1024, kMaskHeight = 2034 + 69;

// The stone belongs to the largest page and goes on beyond it. The file holds it three times enlarged, black where the parchment lies.
constexpr int kStoneWidth = 1368, kStoneHeight = 768, kLargest = 1024, kSide = (kStoneWidth - kLargest) / 2, kLarge = 3;
constexpr int kBand = 224;                  // so many columns from the edge show stone at any height, for screens wider than 16:9

struct Shown {
    const Page *page = nullptr;
    RECT place{};                           // in the picture of the game
    int pageX = 0;                          // where the page begins in `place`
    std::vector<uint8_t> sprite;            // in the format of the game
    std::vector<uint16_t> colours, stone;   // `stone` for the bars only: without the buttons
    Pixels buttons;                         // for them, too: opacity of the buttons that are part of the old stone
    uint32_t window = 0, bar = 0;           // for them, too: where the picture came from
    std::vector<std::shared_ptr<HdImage>> images;
} g_shown[std::size(kPages)];
bool g_available = true;                    // else the pages get soft borders like all others
bool g_barShown = false, g_barBefore = false;   // the new one, in this picture and in the last one
struct { uint32_t pixels, sprite; const Page *page; } g_bar{};      // drawn into a window since the last picture
int g_unused = 0;                           // pictures since one was shown last
constexpr int kIdle = 400;                  // after so many everything goes
// Return addresses in 0x44be80, where the game covers what is left and right of the bar with black. div.exe 1.0.0.62
constexpr uint32_t kCoversLeft = 0x44beec, kCoversRight = 0x44bf15;

bool isBar(const Page &page) { return &page - kPages >= kBars; }
double scaleOf(const Page &page) { return double(page.width) / kLargest; }

// --- the images of the game -------------------------------------------------------------------------------------

// Which page an image is, null for all others.
const Page *pageOf(const uint8_t *image) {
    // The answers for the last images of each size: they are drawn again in every picture.
    static struct { uint32_t address; uint16_t mark; bool answer; } before[std::size(kPages)];
    int16_t size[2];
    memcpy(size, image + 8, sizeof size);
    for (size_t i = 0; i < std::size(kPages); ++i) {
        const Page &page = kPages[i];
        if (size[0] != page.width || size[1] != page.height) continue;
        const uint16_t *const middle = spriteRow(image, page.height / 2, page.width);
        if (!middle) return nullptr;
        const uint16_t mark = middle[page.width / 3];
        if (before[i].address != reinterpret_cast<uint32_t>(image) || before[i].mark != mark)
            before[i] = {reinterpret_cast<uint32_t>(image), mark, spriteSum(image, page.width, page.height) == page.sum};
        return before[i].answer ? &page : nullptr;
    }
    return nullptr;
}

// --- the stone --------------------------------------------------------------------------------------------------

// The part of the stone behind a page, enlarged, with holes where the page shows.
struct Stone {
    Pixels pixels;
    double x = 0, y = 0;                    // where it begins in the place of the page
};

bool readFiles(Pixels *stone, Pixels *masks) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool read = readResource(IDR_JOURNAL_STONE, kStoneWidth * kLarge, kStoneHeight * kLarge, stone) &&
                      readResource(IDR_JOURNAL_MASKS, kMaskWidth, kMaskHeight, masks);
    if (SUCCEEDED(com)) CoUninitialize();
    return read;
}

// Column of the file. Beyond its edges the stone goes on as its own mirror image.
int columnOf(int x) {
    constexpr int kWidth = kStoneWidth * kLarge, kRepeat = kBand * kLarge;
    if (x >= 0 && x < kWidth) return x;
    int away = (x < 0 ? -1 - x : x - kWidth) % (2 * kRepeat);
    if (away >= kRepeat) away = 2 * kRepeat - 1 - away;
    return x < 0 ? away : kWidth - 1 - away;
}

Pixels maskOf(const Pixels &masks, const Page &page) {
    Pixels mask;
    mask.width = page.width;
    mask.height = page.height;
    mask.data.reserve(size_t(page.width) * page.height);
    for (int y = 0; y < page.height; ++y) {
        const auto row = masks.data.begin() + size_t(page.row + y) * masks.width;
        mask.data.insert(mask.data.end(), row, row + page.width);
    }
    return mask;
}

bool cutStone(const Shown &to, Stone *stone, Pixels *mask) {
    Pixels file, masks;
    if (!readFiles(&file, &masks)) return false;
    *mask = maskOf(masks, *to.page);
    const double scale = scaleOf(*to.page), left = kSide - to.pageX / scale, top = kStoneHeight - to.page->height / scale;     // in pixels of the largest page
    const int firstX = int(std::floor(left * kLarge)), firstY = int(std::floor(top * kLarge));
    auto rounded = [](double value) { return (int(std::ceil(value)) + 4) & ~3; };       // for the smaller versions of the texture
    Pixels &out = stone->pixels;
    out.width = rounded((to.place.right - to.place.left) / scale * kLarge);
    out.height = rounded(to.page->height / scale * kLarge);
    out.data.resize(size_t(out.width) * out.height);
    stone->x = (double(firstX) / kLarge - left) * scale;
    stone->y = (double(firstY) / kLarge - top) * scale;
    for (int y = 0; y < out.height; ++y) {
        const int fromY = std::min(firstY + y, file.height - 1);
        const double maskY = stone->y + (y + 0.5) / kLarge * scale - 0.5;
        for (int x = 0; x < out.width; ++x) {
            const double maskX = stone->x + (x + 0.5) / kLarge * scale - to.pageX - 0.5;
            // On the bar of the map the game draws the buttons itself, above the stone.
            const float hole = isBar(*to.page) || maskX <= -1 || maskX >= mask->width ? 0 : maskAt(*mask, 0, maskX, std::min(maskY, mask->height - 1.0));
            out.data[size_t(y) * out.width + x] = (file.at(columnOf(firstX + x), fromY) & 0xffffff) | uint32_t((1 - hole) * 255 + 0.5f) << 24;
        }
    }
    return true;
}

// The picture in the resolution of the game.
bool compose(Shown &to, const uint8_t *image) {
    Stone stone;
    Pixels mask;
    if (!cutStone(to, &stone, &mask)) return false;
    const int width = to.place.right - to.place.left, height = to.place.bottom - to.place.top;
    const double texels = kLarge / scaleOf(*to.page);
    to.colours.resize(size_t(width) * height);
    for (int y = 0; y < height; ++y) {
        const uint16_t *const row = spriteRow(image, y, to.page->width);
        const int top = std::max(int((y - stone.y) * texels + 0.5), 0), bottom = std::min(int((y + 1 - stone.y) * texels + 0.5), stone.pixels.height);
        for (int x = 0; x < width; ++x) {
            const int left = std::max(int((x - stone.x) * texels + 0.5), 0), right = std::min(int((x + 1 - stone.x) * texels + 0.5), stone.pixels.width);
            Colour sum;
            for (int j = top; j < bottom; ++j)
                for (int i = left; i < right; ++i) {
                    const Colour c = colourOf(stone.pixels.at(i, j));
                    sum = {sum.r + c.r, sum.g + c.g, sum.b + c.b};
                }
            const float count = float(std::max((bottom - top) * (right - left), 1));
            sum = {sum.r / count, sum.g / count, sum.b / count};
            if (const int at = x - to.pageX; !isBar(*to.page) && at >= 0 && at < to.page->width) {
                const uint16_t p = row[at];
                const Colour own{(p >> 11) * 255 / 31.f, (p >> 5 & 63) * 255 / 63.f, (p & 31) * 255 / 31.f};
                sum = mixed(sum, own, (mask.at(at, y) & 255) / 255.f);
            }
            auto bits = [](float value, int most) { return std::clamp(int(value * most / 255 + 0.5f), 0, most); };
            to.colours[size_t(y) * width + x] = uint16_t(bits(sum.r, 31) << 11 | bits(sum.g, 63) << 5 | bits(sum.b, 31));
        }
    }
    if (isBar(*to.page)) {
        to.stone = to.colours;
        to.buttons = std::move(mask);
    }
    to.sprite = buildSprite(to.colours, width, height, image);
    return true;
}

// The buttons change with the mouse. They are where the window differs from the old stone, or where that shows buttons itself.
void copyButtons(Shown &to, const uint8_t *window, const uint8_t *bar) {
    const int width = to.place.right - to.place.left;
    for (int y = 0; y < to.page->height; ++y) {
        const uint16_t *const own = spriteRow(window, y, to.page->width), *const old = spriteRow(bar, y, to.page->width);
        const uint16_t *const stone = to.stone.data() + size_t(y) * width + to.pageX;
        uint16_t *const out = to.colours.data() + size_t(y) * width + to.pageX;
        for (int x = 0; x < to.page->width; ++x) out[x] = own[x] == old[x] && (to.buttons.at(x, y) & 255) < 20 ? stone[x] : own[x];
    }
}

// The picture for a page that begins at column x and row y. Null if there is nothing to fill.
Shown *prepare(const Page &page, const uint8_t *image, int x, int y) {
    const RECT shown = shownOfPage();
    if (shown.right - shown.left < page.width * 1.01) return nullptr;       // 4:3
    // After a change of the monitor the game may still run in its old size, then the page lies elsewhere.
    if (x < shown.left || x + page.width > shown.right) return nullptr;
    const RECT place{shown.left, y, shown.right, y + page.height};
    Shown &to = g_shown[&page - kPages];
    if (to.page && EqualRect(&place, &to.place) && to.pageX == x - place.left) return &to;
    to = {};
    to.page = &page;
    to.place = place;
    to.pageX = x - place.left;
    try {
        if (compose(to, image)) return &to;
    } catch (const std::bad_alloc &) {
    }
    logLine("the stone behind the journal stays as it is");
    to = {};
    g_available = false;
    return nullptr;
}

// The page from the HD pack and the stone with its holes above it. Without the pack only the picture in the resolution of the game.
std::vector<std::shared_ptr<HdImage>> buildImages(ID3D11Device *device, const Shown &to) {
    Pixels plain, mask;
    plain.width = to.place.right - to.place.left;
    plain.height = to.place.bottom - to.place.top;
    plain.data.reserve(to.colours.size());
    for (const uint32_t p : isBar(*to.page) ? to.stone : to.colours) {
        const uint32_t r = p >> 11, g = p >> 5 & 63, b = p & 31;
        plain.data.push_back(0xff000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2));
    }
    const auto page = packImage(device, kBank, to.page->number);
    std::shared_ptr<HdImage> above, below;
    if (page && page->width == to.page->width && page->height == to.page->height) {
        Stone stone;
        try {
            if (cutStone(to, &stone, &mask))
                if (auto view = textureOf(device, stone.pixels, kMips))
                    // A texel of an HD image is a quarter of a pixel, one of the stone a third.
                    above = layer(view, stone.pixels.width, stone.pixels.height, scaleOf(*to.page) * 4 / kLarge, stone.x, stone.y);
        } catch (const std::bad_alloc &) {
            logLine("no memory for the stone behind the journal in HD");
        }
    }
    below = above && !isBar(*to.page) ? layer(page->hd, page->hdWidth, page->hdHeight, 1, to.pageX + page->left, page->top) : layer(nullptr, 0, 0, 1, 0, 0);
    below->width = plain.width;
    below->height = plain.height;
    below->original = textureOf(device, plain, 1);
    std::vector<std::shared_ptr<HdImage>> images{below};
    if (above) images.push_back(above);
    return images;
}

} // namespace

void noteJournalBar(uint32_t pixels, uint32_t sprite) {
    if (!g_available) return;
    const Page *const page = pageOf(reinterpret_cast<const uint8_t *>(sprite));
    if (page && isBar(*page)) g_bar = {pixels, sprite, page};
}

bool changeJournalImage(const uint32_t *arguments, uint32_t caller, uint32_t *changed, bool *wide) {
    if (!g_available) return false;
    if (caller == kCoversLeft || caller == kCoversRight) {
        if (!g_barShown && !g_barBefore) return false;
        std::copy(arguments, arguments + kImageArguments, changed);
        changed[3] = 0;     // below the bar, which has a depth of -1
        return true;
    }
    const auto *image = reinterpret_cast<const uint8_t *>(arguments[0]);
    const Page *page = nullptr;
    if (caller != kShowsWindow) page = pageOf(image);
    else if (g_bar.page) {
        int16_t size[2];
        memcpy(size, image + 8, sizeof size);
        const bool same = size[0] == g_bar.page->width && size[1] == g_bar.page->height && reinterpret_cast<uint32_t>(spriteRow(image, 0, size[0])) == g_bar.pixels;
        bool whole = same;
        for (int y = 0; whole && y < size[1]; ++y) whole = spriteRow(image, y, size[0]) != nullptr;
        if (whole) page = g_bar.page;
    }
    if (!page || isBar(*page) != (caller == kShowsWindow)) return false;
    Shown *const shown = prepare(*page, image, int(arguments[1]), int(arguments[2]));
    if (!shown) return false;
    if (isBar(*page)) {
        g_barShown = true;
        shown->window = arguments[0];
        shown->bar = g_bar.sprite;
        copyButtons(*shown, image, reinterpret_cast<const uint8_t *>(g_bar.sprite));
    }
    std::copy(arguments, arguments + kImageArguments, changed);
    changed[0] = reinterpret_cast<uint32_t>(shown->sprite.data());
    changed[1] = shown->place.left;
    return *wide = true;
}

const std::vector<std::shared_ptr<HdImage>> &journalImages(ID3D11Device *device, uint32_t address) {
    static const std::vector<std::shared_ptr<HdImage>> none;
    for (Shown &s : g_shown) {
        if (s.sprite.empty() || address != reinterpret_cast<uint32_t>(s.sprite.data())) continue;
        if (s.images.empty()) s.images = buildImages(device, s);
        return s.images;
    }
    return none;
}

JournalWindow journalWindow(uint32_t address) {
    for (const Shown &s : g_shown)
        if (s.window && !s.sprite.empty() && address == reinterpret_cast<uint32_t>(s.sprite.data())) return {s.window, s.bar, s.pageX};
    return {address, 0, 0};
}

void tidyJournal(bool shown) {
    g_bar = {};
    g_barBefore = std::exchange(g_barShown, false);
    g_unused = shown ? 0 : std::min(g_unused + 1, kIdle);
    if (g_unused != kIdle) return;
    for (Shown &s : g_shown)
        if (s.page) s = {};
}

void forgetJournalImages() {
    for (Shown &s : g_shown) s.images.clear();
}
