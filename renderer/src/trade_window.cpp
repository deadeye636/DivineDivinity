#include "trade_window.h"
#include "hd_images.h"
#include "main_menu.h"
#include "patch.h"
#include "pictures.h"
#include "settings.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <new>
#include <string>

using Microsoft::WRL::ComPtr;

namespace {

// Addresses in div.exe 1.0.0.62, see docs/original-engine.md.
constexpr uintptr_t kConstructCall = 0x4a3f0a, kConstruct = 0x533330;       // thiscall with seven arguments
constexpr uintptr_t kFindImage = 0x4e9850;                                  // thiscall (place in the list, list), returns the entry of an image
constexpr uint32_t kEntrySize = 0x10, kEntrySprite = 0x08;
constexpr uintptr_t kReadLineCalls[] = {0x534310, 0x53439d}, kReadLine = 0x534240;   // cdecl, the next line of a layout file
constexpr uintptr_t kLine = 0x745718, kScreenHeight = 0x64d9bc;
constexpr size_t kLineSize = 0x100;

// The pictures of the window in bank 8: the frame, the backgrounds of the four lists, and the covers that lie on two of them during repair and
// identify. `first` to `last` are the rows between the ornaments and arrows. They are repeated, and in `soft` rows one repetition fades into the next.
// `calls`: where the game looks the picture up. The covers are recognised by their `sum` when they are drawn.
struct Part { int number, width, height, first, last, soft; uintptr_t calls[3]; uint64_t sum; };
constexpr int kBank = 8, kCovers = 5;       // the first one of the covers
constexpr Part kParts[] = {{5, 454, 362, 136, 252, 14, {0x53346a, 0x531c77, 0x532549}, 0},
                           {88, 104, 244, 32, 212, 14, {0x5336d8, 0x531ccb}, 0},
                           {89, 104, 244, 32, 212, 14, {0x5337ff, 0x531e28}, 0},
                           {90, 104, 244, 32, 212, 14, {0x533936, 0x531f94}, 0},
                           {91, 104, 244, 32, 212, 14, {0x533a6e, 0x532100}, 0},
                           {116, 79, 240, 190, 230, 12, {}, 0xb891ae562561a4f4},
                           {117, 79, 240, 190, 230, 12, {}, 0xb83ea491583dd1c5}};
constexpr int kPartCount = int(std::size(kParts)), kUsual = kParts[0].height;
constexpr int kFree = 16;                   // rows of the picture that stay free above and below, together

// What moves down in the layout, tradepl.bmg: both buttons at the bottom, and the lower edge of the lists.
struct Change { const char *before; int row; };
constexpr Change kChanges[] = {{"position (135, ", 324}, {"position (257, ", 324}, {"content area (2, 2) - (103, ", 242}, {"content area (8, 8) - (78, ", 230}};

struct Tall {
    uint8_t entry[kEntrySize]{};            // takes the place of that of the game
    std::vector<uint16_t> colours;
    std::vector<uint8_t> sprite;            // in the format of the game
    bool filled = false;                    // black until the game asks for it
    std::vector<std::shared_ptr<HdImage>> images;
} g_tall[kPartCount];
bool g_available = false;
bool g_loading = false;                     // the window is being made
int g_more = 0;                             // rows added to the window that was opened last
int g_unused = 0;                           // pictures since its images were asked for
constexpr int kIdle = 400;                  // after so many the textures go
constexpr int kScale = 4;

// --- the pictures -----------------------------------------------------------------------------------------------

// Where a row of the taller picture comes from: two rows of the original and how much of the second one.
struct Source { int row, next; float part; };
Source sourceOf(const Part &part, int more, int scale, int y) {
    const int first = part.first * scale, soft = part.soft * scale, step = part.last * scale - first - soft, all = more * scale;
    const int copies = (all + step - 1) / step;
    auto shift = [&](int copy) { return copies ? int(int64_t(all) * copy / copies) : 0; };
    for (int copy = copies; copy > 0; --copy) {
        const int from = first + shift(copy);
        if (y < from) continue;
        const int row = y - shift(copy);
        if (y >= from + soft) return {row, row, 0};
        return {y - shift(copy - 1), row, (y - from + 0.5f) / soft};
    }
    return {y, y, 0};
}

// The picture of the game as rows of pixels. False if it has holes or another size.
bool readSprite(const uint8_t *sprite, const Part &part, const uint16_t **rows) {
    int16_t size[2];
    memcpy(size, sprite + 8, sizeof size);
    if (size[0] != part.width || size[1] != part.height) return false;
    for (int y = 0; y < part.height; ++y)
        if (!(rows[y] = spriteRow(sprite, y, part.width))) return false;
    return true;
}

uint16_t mixed565(uint16_t a, uint16_t b, float part) {
    auto channel = [&](int shift, int most) {
        const int from = a >> shift & most, to = b >> shift & most;
        return int(from + (to - from) * part + 0.5f) << shift;
    };
    return uint16_t(channel(11, 31) | channel(5, 63) | channel(0, 31));
}

// Needs the room prepared by makeRoom.
bool stretch(const Part &part, const uint8_t *sprite, Tall *to) {
    const uint16_t *rows[kUsual];
    if (!readSprite(sprite, part, rows)) return false;
    for (int y = 0; y < part.height + g_more; ++y) {
        const Source from = sourceOf(part, g_more, 1, y);
        uint16_t *const out = to->colours.data() + size_t(y) * part.width;
        for (int x = 0; x < part.width; ++x) out[x] = from.part ? mixed565(rows[from.row][x], rows[from.next][x], from.part) : rows[from.row][x];
    }
    memcpy(to->sprite.data(), sprite, 8);
    return true;
}

// Takes the place of kFindImage at the calls for one of the parts.
template <int Index> uint32_t __fastcall findImage(void *self, void *, int place, int list) {
    const uint32_t entry = reinterpret_cast<uint32_t(__thiscall *)(void *, int, int)>(kFindImage)(self, place, list);
    if (!g_more || !entry) return entry;
    Tall &tall = g_tall[Index];
    if (!tall.filled && !stretch(kParts[Index], *reinterpret_cast<const uint8_t *const *>(entry + kEntrySprite), &tall)) {
        // From the next time on the window is that of the original. The frame is looked up first, before anything is laid out, so there it is not
        // too late for this window. A list has to be as tall as its layout, so it stays black this time.
        logLine("picture %d of the trade window is not the known one", kParts[Index].number);
        g_available = false;
        if (Index == 0) {
            g_more = 0;
            return entry;
        }
    }
    tall.filled = true;
    const auto sprite = reinterpret_cast<uint32_t>(tall.sprite.data());
    memcpy(tall.entry, reinterpret_cast<const void *>(entry), kEntrySize);
    memcpy(tall.entry + kEntrySprite, &sprite, sizeof sprite);
    return reinterpret_cast<uint32_t>(tall.entry);
}

// --- the layout -------------------------------------------------------------------------------------------------

int __cdecl readLine() {
    const int read = reinterpret_cast<int(__cdecl *)()>(kReadLine)();
    if (!read || !g_loading || !g_more) return read;
    char *const line = reinterpret_cast<char *>(kLine);
    char *const text = line + strspn(line, " \t");       // lines in comments begin with a brace
    for (const Change &c : kChanges) {
        const std::string before = c.before + std::to_string(c.row);
        if (strncmp(text, before.c_str(), before.size())) continue;
        const std::string changed = c.before + std::to_string(c.row + g_more) + (text + before.size());
        if (text - line + changed.size() < kLineSize) memcpy(text, changed.c_str(), changed.size() + 1);
        break;
    }
    return read;
}

// Before the window is made, because then nothing may fail any more.
bool makeRoom(int more) {
    try {
        for (int i = 0; i < kPartCount; ++i) {
            const uint8_t nothing[8]{};
            Tall &tall = g_tall[i];
            tall = {};
            tall.colours.resize(size_t(kParts[i].width) * (kParts[i].height + more));
            tall.sprite = buildSprite(tall.colours, kParts[i].width, kParts[i].height + more, nothing);
        }
        return true;
    } catch (const std::bad_alloc &) {
        for (Tall &t : g_tall) t = {};
        return false;
    }
}

uint32_t __fastcall construct(void *self, void *, int a, int b, int c, int d, int e, int f, int g) {
    const int room = std::max(*reinterpret_cast<const int *>(kScreenHeight) - kFree - kUsual, 0);
    const int more = g_available ? int(std::lround(room * g_settings.tradeHeight)) : 0;
    if (more != g_more) g_more = !more || makeRoom(more) ? more : 0;
    g_loading = true;
    const uint32_t result = reinterpret_cast<uint32_t(__thiscall *)(void *, int, int, int, int, int, int, int)>(kConstruct)(self, a, b, c, d, e, f, g);
    g_loading = false;
    return result;
}

// --- the pictures in HD -----------------------------------------------------------------------------------------

std::vector<std::shared_ptr<HdImage>> buildImages(ID3D11Device *device, const Part &part, const Tall &tall) {
    Pixels plain;
    plain.width = part.width;
    plain.height = part.height + g_more;
    plain.data.reserve(tall.colours.size());
    for (const uint32_t p : tall.colours) {
        const uint32_t r = p >> 11, g = p >> 5 & 63, b = p & 31;
        plain.data.push_back(0xff000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2));
    }
    ComPtr<ID3D11ShaderResourceView> view;
    Pixels whole, large;
    const auto pack = packImage(device, kBank, part.number);
    try {
        if (pack && pack->width == part.width && pack->height == part.height && renderPack(device, *pack, 0, 0, part.width * kScale, part.height * kScale, kScale, &whole)) {
            large.width = whole.width;
            large.height = plain.height * kScale;
            large.data.resize(size_t(large.width) * large.height);
            for (int y = 0; y < large.height; ++y) {
                const Source from = sourceOf(part, g_more, kScale, y);
                for (int x = 0; x < large.width; ++x) {
                    const Colour c = mixed(colourOf(whole.at(x, from.row)), colourOf(whole.at(x, from.next)), from.part);
                    large.data[size_t(y) * large.width + x] = 0xff000000u | uint32_t(c.b + 0.5f) << 16 | uint32_t(c.g + 0.5f) << 8 | uint32_t(c.r + 0.5f);
                }
            }
            view = textureOf(device, large, kMips);
        }
    } catch (const std::bad_alloc &) {
        logLine("no memory for the trade window in HD");
    }
    auto image = layer(view, large.width, large.height, 1, 0, 0);
    image->width = plain.width;
    image->height = plain.height;
    image->original = textureOf(device, plain, 1);
    return {image};
}

template <int Index> bool known() {
    for (const uintptr_t call : kParts[Index].calls)
        if (call && !callMatches(call, kFindImage)) return false;
    return true;
}
template <int Index> bool redirect() {
    bool done = true;
    for (const uintptr_t call : kParts[Index].calls)
        if (call) done = redirectCall(call, kFindImage, reinterpret_cast<void *>(&findImage<Index>)) && done;
    return done;
}

} // namespace

void startTradeWindow() {
    bool matches = callMatches(kConstructCall, kConstruct) && known<0>() && known<1>() && known<2>() && known<3>() && known<4>();
    for (const uintptr_t call : kReadLineCalls) matches = matches && callMatches(call, kReadLine);
    // Without rows to add every one of them does what the game does, so a part of them does no harm.
    g_available = matches && redirect<0>() && redirect<1>() && redirect<2>() && redirect<3>() && redirect<4>();
    for (const uintptr_t call : kReadLineCalls) g_available = g_available && redirectCall(call, kReadLine, reinterpret_cast<void *>(&readLine));
    g_available = g_available && redirectCall(kConstructCall, kConstruct, reinterpret_cast<void *>(&construct));
    if (!g_available) logLine("trade window as in the original, unknown game version");
}

bool tradeWindowAvailable() { return g_available; }

bool changeTradeCover(const uint32_t *arguments, uint32_t *changed) {
    if (!g_more) return false;
    const auto *image = reinterpret_cast<const uint8_t *>(arguments[0]);
    int16_t size[2];
    memcpy(size, image + 8, sizeof size);
    if (size[0] != kParts[kCovers].width || size[1] != kParts[kCovers].height) return false;
    // The answer for the last image, both lists have the same cover.
    static uint32_t address = 0;
    static uint16_t mark = 0;
    static int found = -1;
    const uint16_t *const middle = spriteRow(image, size[1] / 2, size[0]);
    if (!middle) return false;
    if (address != arguments[0] || mark != middle[size[0] / 2]) {
        const uint64_t sum = spriteSum(image, size[0], size[1]);
        address = arguments[0];
        mark = middle[size[0] / 2];
        found = -1;
        for (int i = kCovers; i < kPartCount; ++i)
            if (sum == kParts[i].sum) found = i;
        static bool said = false;
        if (found < 0 && !said) {
            said = true;
            logLine("an image as large as a cover of the trade window is not a known one");
        }
    }
    if (found < 0) return false;
    Tall &tall = g_tall[found];
    if (!tall.filled) tall.filled = stretch(kParts[found], image, &tall);
    std::copy(arguments, arguments + kImageArguments, changed);
    changed[0] = reinterpret_cast<uint32_t>(tall.sprite.data());
    return true;
}

const std::vector<std::shared_ptr<HdImage>> &tradeImages(ID3D11Device *device, uint32_t address) {
    static const std::vector<std::shared_ptr<HdImage>> none;
    for (int i = 0; i < kPartCount; ++i) {
        Tall &tall = g_tall[i];
        if (tall.sprite.empty() || address != reinterpret_cast<uint32_t>(tall.sprite.data())) continue;
        g_unused = 0;
        if (tall.images.empty()) tall.images = buildImages(device, kParts[i], tall);
        return tall.images;
    }
    return none;
}

void tidyTradeWindow() {
    g_unused = std::min(g_unused + 1, kIdle);
    if (g_unused == kIdle) forgetTradeImages();
}

void forgetTradeImages() {
    for (Tall &t : g_tall) t.images.clear();
}
