#include "trade_window.h"
#include "hd_images.h"
#include "main_menu.h"
#include "patch.h"
#include "pictures.h"
#include "settings.h"
#include "window_parts.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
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
constexpr uintptr_t kOuterBoxCalls[] = {0x5337c3, 0x533b66}, kLoadLayout = 0x461d50;    // thiscall with three arguments: the first and the last list
constexpr uintptr_t kLine = 0x745718, kScreenWidth = 0x64d9b8, kScreenHeight = 0x64d9bc;
// The class of the lists: the slot of the method that draws the things, thiscall (surface, x, y, depth), and a place in its loop, once it is clear that
// the thing is shown.
constexpr uintptr_t kDrawListSlot = 0x619f00, kDrawList = 0x531580, kPlaceThing = 0x5316dd, kPrice = 0x521ab0;
constexpr uint32_t kPlaceThingRest = 0x5316e5;
constexpr uint8_t kPlaceThingBytes[] = {0x8b, 0x4c, 0x24, 0x10, 0x0f, 0xbf, 0x51, 0x08};
constexpr size_t kLineSize = 0x100;

// The outer lists can show two or three things side by side. For each one more they become wider by the width of three ornaments beside the portraits.
constexpr int kOneMore = 90;

// The pictures of the window in bank 8: the frame, the backgrounds of the four lists, and the covers that lie on the last two of them during repair and
// identify. `first` to `last` are the rows between the ornaments and arrows. They are repeated, and in `soft` rows one repetition fades into the next.
// `calls`: where the game looks the picture up. The covers are recognised by their `sum` when they are drawn, the wide ones are for the last list.
enum class Wide { kNever, kFrame, kList, kCover };
struct Range { int first, last, soft; };
struct Part { int number, width, height; Range rows; Wide wide; uintptr_t calls[3]; uint64_t sum; };
constexpr int kBank = 8, kCovers = 5, kWideCovers = 7;      // the first ones of the covers
constexpr Range kListRows{32, 212, 14}, kCoverRows{190, 230, 12};
constexpr Part kParts[] = {{5, 454, 362, {136, 252, 14}, Wide::kFrame, {0x53346a, 0x531c77, 0x532549}, 0},
                           {88, 104, 244, kListRows, Wide::kList, {0x5336d8, 0x531ccb}, 0},
                           {89, 104, 244, kListRows, Wide::kNever, {0x5337ff, 0x531e28}, 0},
                           {90, 104, 244, kListRows, Wide::kNever, {0x533936, 0x531f94}, 0},
                           {91, 104, 244, kListRows, Wide::kList, {0x533a6e, 0x532100}, 0},
                           {116, 79, 240, kCoverRows, Wide::kNever, {}, 0xb891ae562561a4f4},
                           {117, 79, 240, kCoverRows, Wide::kNever, {}, 0xb83ea491583dd1c5},
                           {116, 79, 240, kCoverRows, Wide::kCover, {}, 0},
                           {117, 79, 240, kCoverRows, Wide::kCover, {}, 0}};
constexpr int kPartCount = int(std::size(kParts)), kUsual = kParts[0].height;
constexpr int kFree = 16;                   // rows of the picture that stay free above and below, together

// What moves in the layout, tradepl.bmg: the buttons and the second portrait, and the edges of the lists.
struct Change { const char *before; int right, down; bool box; };      // how many times g_wider and g_more
constexpr Change kChanges[] = {{"position (135, 324)", 1, 1, false}, {"position (257, 324)", 1, 1, false}, {"position (375, 15)", 2, 0, false},
                               {"position (141, 15)", 1, 0, false}, {"position (250, 15)", 1, 0, false}, {"position (87, 49)", 1, 0, false}, {"position (337, 49)", 1, 0, false},
                               {"content area (2, 2) - (103, 242)", 1, 1, true}, {"content area (8, 8) - (78, 230)", 1, 1, true}};
// The same in the window itself: where the second portrait and the second to fourth list lie.
struct Moved { uint32_t field; int right; };
constexpr Moved kMoved[] = {{0x4c, 2}, {0x9c, 1}, {0xb8, 1}, {0xd4, 1}};

struct Tall {
    uint8_t entry[kEntrySize]{};            // takes the place of that of the game
    std::vector<uint16_t> colours;
    std::vector<uint8_t> sprite;            // in the format of the game
    bool filled = false;                    // black until the game asks for it
    std::vector<std::shared_ptr<HdImage>> images;
} g_tall[kPartCount];
bool g_available = false, g_columnsAvailable = false;
bool g_loading = false;                     // the window is being made
bool g_outerBox = false;                    // the layout of one of the outer lists is being read
int g_more = 0;                             // rows added to the window that was opened last
int g_sideBySide = 1;                       // how many things its outer lists show side by side
int g_wider = 0;                            // the pixels each of these lists is wider for that
int g_outerX = 0;                           // where the last list was drawn
int g_unused = 0;                           // pictures since its images were asked for
constexpr int kIdle = 400;                  // after so many the textures go
constexpr int kScale = 4;

// --- the pictures -----------------------------------------------------------------------------------------------

int addedColumns(const Part &part) { return part.wide == Wide::kNever ? 0 : part.wide == Wide::kFrame ? 2 * g_wider : g_wider; }

// Where a row or column of the larger picture comes from: two of the original and how much of the second one.
struct Source { int first, second; float part; };
Source sourceOf(const Range &range, int more, int scale, int y) {
    const int first = range.first * scale, soft = range.soft * scale, step = range.last * scale - first - soft, all = more * scale;
    const int copies = (all + step - 1) / step;
    auto shift = [&](int copy) { return copies ? int(int64_t(all) * copy / copies) : 0; };
    for (int copy = copies; copy > 0; --copy) {
        const int from = first + shift(copy);
        if (y < from) continue;
        const int place = y - shift(copy);
        if (y >= from + soft) return {place, place, 0};
        return {y - shift(copy - 1), place, (y - from + 0.5f) / soft};
    }
    return {y, y, 0};
}

// The columns of the frame that are repeated, from `row` on: leaves, the ornaments, the balance buttons, sums and lists, leaves.
// Beside the balance buttons there is no room for that. What is new there comes from the ornaments, `kLift` rows above.
struct Zone { int row; Range left, right; };
constexpr Zone kZones[] = {{0, {25, 95, 12}, {358, 428, 12}}, {15, {100, 133, 3}, {320, 353, 3}}, {49, {}, {}}, {74, {30, 80, 12}, {354, 404, 12}}, {349, {30, 90, 10}, {363, 423, 10}}};
constexpr int kOrnaments = 1, kLift = 30, kMiddle = 227;
constexpr int kPortrait = 80, kBalance = 87, kOtherBalance = 367, kOtherPortrait = 374;     // columns between which that is
constexpr Range kListColumns{17, 67, 12}, kCoverColumns{14, 66, 12};

struct Column { Source from; int up; };
std::vector<Column> columnsOf(const Part &part, int zone, int scale) {
    std::vector<Column> columns(size_t(part.width + addedColumns(part)) * scale);
    const int more = g_wider * scale;
    for (int x = 0; x < int(columns.size()); ++x) {
        Column &c = columns[x];
        c = {{x, x, 0}, 0};
        if (!addedColumns(part)) continue;
        if (part.wide == Wide::kList) {
            c.from = sourceOf(kListColumns, g_wider, scale, x);
            continue;
        }
        const bool left = x < kMiddle * scale + more;
        const bool lifted = !kZones[zone].left.last;
        if (lifted && !(x >= kPortrait * scale && x < kBalance * scale + more) && !(x >= kOtherBalance * scale + more && x < kOtherPortrait * scale + 2 * more)) {
            const int from = x < kPortrait * scale ? x : x < kOtherBalance * scale + more ? x - more : x - 2 * more;
            c.from = {from, from, 0};
            continue;
        }
        const Zone &z = kZones[lifted ? kOrnaments : zone];
        c.from = left ? sourceOf(z.left, g_wider, scale, x) : sourceOf(z.right, g_wider, scale, x - more);
        c.up = lifted ? kLift * scale : 0;
    }
    return columns;
}

using Line = std::vector<Colour>;
void mixInto(Line *line, const Line &other, float part) {
    for (size_t x = 0; x < line->size(); ++x) (*line)[x] = mixed((*line)[x], other[x], part);
}

// `at` gives a pixel of the original picture, or of the one from the HD pack that is `scale` times as large. `put` takes the rows of the larger picture.
template <class At, class Put> void paint(const Part &part, int scale, const At &at, const Put &put) {
    const int zones = part.wide == Wide::kFrame && g_wider ? int(std::size(kZones)) : 1;
    std::vector<std::vector<Column>> columns;
    for (int zone = 0; zone < zones; ++zone) columns.push_back(columnsOf(part, zone, scale));
    Line line(columns[0].size()), other(line.size());
    auto read = [&](int row, Line *to) {
        int zone = zones - 1;
        while (zone && row < kZones[zone].row * scale) --zone;
        for (size_t x = 0; x < to->size(); ++x) {
            const Column &c = columns[zone][x];
            (*to)[x] = at(c.from.first, row - c.up);
            if (c.from.part) (*to)[x] = mixed((*to)[x], at(c.from.second, row - c.up), c.from.part);
        }
    };
    for (int y = 0; y < (part.height + g_more) * scale; ++y) {
        const Source from = sourceOf(part.rows, g_more, scale, y);
        read(from.first, &line);
        if (from.part) {
            read(from.second, &other);
            mixInto(&line, other, from.part);
        }
        put(y, line);
    }
}

float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// The wide cover: its picture in the middle, on the plain red of its lower rows. The light around the picture goes on to both sides.
template <class At, class Put> void paintCover(const Part &part, int scale, const At &at, const Put &put) {
    const int width = part.width * scale, wide = width + g_wider * scale, height = part.height * scale, tall = height + g_more * scale;
    const int edge = 12 * scale, side = g_wider * scale / 2, reach = 12 * scale;
    const int first = part.rows.first * scale, soft = part.rows.soft * scale, step = part.rows.last * scale - first - soft;
    std::vector<Source> columns(wide);
    for (int x = 0; x < wide; ++x) columns[x] = sourceOf(kCoverColumns, g_wider, scale, x);
    // How much brighter than the plain red each row is at the edges of the picture.
    std::vector<float> glow[2];
    double plain = 0;
    for (int y = first; y < first + step; ++y)
        for (int x = edge; x < width - edge; ++x) plain += at(x, y).r;
    plain = std::max(plain / (double(step) * (width - 2 * edge)), 1.0);
    for (int right = 0; right < 2; ++right) {
        std::vector<double> sums(height + 1);
        for (int y = 0; y < height; ++y) {
            sums[y + 1] = sums[y];
            for (int x = 2 * scale; x < 8 * scale; ++x) sums[y + 1] += at(right ? width - 1 - x : x, y).r / (6 * scale);
        }
        for (int y = 0; y < height; ++y) {
            const int from = std::max(y - reach, 0), to = std::min(y + reach + 1, height);
            glow[right].push_back(float(std::clamp((sums[to] - sums[from]) / (to - from) / plain, 1.0, 3.0)) - 1);
        }
    }
    Line line(wide), other(wide);
    auto read = [&](int row, Line *to) {
        for (int x = 0; x < wide; ++x) {
            const Source &c = columns[x];
            (*to)[x] = at(c.first, row);
            if (c.part) (*to)[x] = mixed((*to)[x], at(c.second, row), c.part);
        }
    };
    for (int y = 0; y < tall; ++y) {
        const Source from = sourceOf(part.rows, g_more, scale, y);
        if (y < edge || y >= tall - edge) {
            read(from.first, &line);
        } else {
            const int in = (y - edge) % step;
            read(first + in, &line);
            if (in < soft && y - edge >= step) {
                read(first + step + in, &other);
                mixInto(&line, other, 1 - (in + 0.5f) / soft);
            }
        }
        const float inside = smooth(float(std::min(y, tall - 1 - y) - 5 * scale) / scale);
        for (int x = 0; x < wide; ++x) {
            const int in = x - side, out = in < 0 ? -in : in - width + 1;
            Colour &c = line[x];
            if (out > 0) {
                const float more = 1 + glow[in >= 0][from.first] * smooth(1 - float(out) / side) * inside;
                c = {std::min(c.r * more, 255.0f), std::min(c.g * more, 255.0f), std::min(c.b * more, 255.0f)};
            } else {
                Colour picture = at(in, from.first);
                if (from.part) picture = mixed(picture, at(in, from.second), from.part);
                c = mixed(c, picture, smooth(float(std::min(in, width - 1 - in)) / (8 * scale)) * inside);
            }
        }
        put(y, line);
    }
}

template <class At, class Put> void paintPart(const Part &part, int scale, const At &at, const Put &put) {
    if (part.wide == Wide::kCover) paintCover(part, scale, at, put);
    else paint(part, scale, at, put);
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

Colour colourOf565(uint16_t p) {
    const int r = p >> 11, g = p >> 5 & 63, b = p & 31;
    return {float(r << 3 | r >> 2), float(g << 2 | g >> 4), float(b << 3 | b >> 2)};
}
uint16_t to565(const Colour &c) { return uint16_t(int(c.r * 31 / 255 + 0.5f) << 11 | int(c.g * 63 / 255 + 0.5f) << 5 | int(c.b * 31 / 255 + 0.5f)); }

// Needs the room prepared by makeRoom.
bool enlarge(const Part &part, const uint8_t *sprite, Tall *to) {
    const uint16_t *rows[kUsual];
    if (!readSprite(sprite, part, rows)) return false;
    const size_t width = part.width + addedColumns(part);
    try {
        paintPart(part, 1, [&](int x, int y) { return colourOf565(rows[y][x]); },
                  [&](int y, const Line &line) { std::transform(line.begin(), line.end(), to->colours.begin() + y * width, to565); });
    } catch (const std::bad_alloc &) {
        return false;
    }
    memcpy(to->sprite.data(), sprite, 8);
    return true;
}

// Takes the place of kFindImage at the calls for one of the parts.
template <int Index> uint32_t __fastcall findImage(void *self, void *, int place, int list) {
    const uint32_t entry = reinterpret_cast<uint32_t(__thiscall *)(void *, int, int)>(kFindImage)(self, place, list);
    if ((!g_more && !g_wider) || !entry) return entry;
    Tall &tall = g_tall[Index];
    if (!tall.filled && !enlarge(kParts[Index], *reinterpret_cast<const uint8_t *const *>(entry + kEntrySprite), &tall)) {
        // From the next time on the window is that of the original. The frame is looked up first, before anything is laid out, so there it is not
        // too late for this window. A list has to be as tall as its layout, so it stays black this time.
        logLine("picture %d of the trade window is not the known one, or no memory", kParts[Index].number);
        g_available = false;
        if (Index == 0) {
            g_more = g_wider = 0;
            g_sideBySide = 1;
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
    if (!read || !g_loading || (!g_more && !g_wider)) return read;
    char *const line = reinterpret_cast<char *>(kLine);
    char *const text = line + strspn(line, " \t");       // lines in comments begin with a brace
    for (const Change &c : kChanges) {
        const size_t length = strlen(c.before);
        if (strncmp(text, c.before, length)) continue;
        // The last two numbers change, all else has to stay, also the end of the line.
        const char *const numbers = strrchr(c.before, '(') + 1;
        int x = 0, y = 0;
        sscanf(numbers, "%d, %d", &x, &y);
        if (!c.box || g_outerBox) x += c.right * g_wider;
        y += c.down * g_more;
        const std::string changed = std::string(c.before, numbers) + std::to_string(x) + ", " + std::to_string(y) + ")" + (text + length);
        if (text - line + changed.size() < kLineSize) memcpy(text, changed.c_str(), changed.size() + 1);
        break;
    }
    return read;
}

uint32_t __fastcall loadOuterBox(void *self, void *, uint32_t file, uint32_t name, uint32_t last) {
    g_outerBox = true;
    const uint32_t result = reinterpret_cast<uint32_t(__thiscall *)(void *, uint32_t, uint32_t, uint32_t)>(kLoadLayout)(self, file, name, last);
    g_outerBox = false;
    return result;
}

// Before the window is made, as its pictures have to stay where they are from then on. Uses g_more and g_wider.
bool makeRoom() {
    for (Tall &t : g_tall) t = {};
    if (!g_more && !g_wider) return true;
    try {
        for (int i = 0; i < (g_wider ? kPartCount : kWideCovers); ++i) {
            const uint8_t nothing[8]{};
            const int width = kParts[i].width + addedColumns(kParts[i]), height = kParts[i].height + g_more;
            g_tall[i].colours.resize(size_t(width) * height);
            g_tall[i].sprite = buildSprite(g_tall[i].colours, width, height, nothing);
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
    const int most = 1 + std::max(*reinterpret_cast<const int *>(kScreenWidth) - kParts[0].width, 0) / (2 * kOneMore);
    const int sideBySide = g_available && g_columnsAvailable ? std::min(g_settings.tradeColumns, most) : 1;
    if (more != g_more || sideBySide != g_sideBySide) {
        g_more = more;
        g_sideBySide = sideBySide;
        g_wider = (sideBySide - 1) * kOneMore;
        if (!makeRoom()) {
            g_more = g_wider = 0;
            g_sideBySide = 1;
        }
    }
    g_loading = true;
    const uint32_t result = reinterpret_cast<uint32_t(__thiscall *)(void *, int, int, int, int, int, int, int)>(kConstruct)(self, a, b, c, d, e, f, g);
    g_loading = false;
    for (const Moved &m : kMoved) *reinterpret_cast<int *>(result + m.field) += m.right * g_wider;
    return result;
}

// --- things side by side ----------------------------------------------------------------------------------------

// The game draws all things of a list in one loop, one below the other, each in the middle of the surface. For each of them we set the row, and give it
// its part of the surface.
struct Surface { uint32_t pixels; int left, top, right, bottom, pitch; };
struct Place { int index, column, y; };
std::vector<Place> g_places;
struct { uint8_t *list = nullptr; Surface *surface; int left, width, x, mouseY; } g_drawn;    // the list that is being drawn, if it has more than one column
constexpr int kGap = 20;                    // between the rows, for the price
constexpr uint32_t kFrameY = 0x1c, kFrameIndex = 0x38, kFrameX = 0xb4;      // on the stack in the loop

template <class T> T &field(const void *object, uint32_t offset) { return *reinterpret_cast<T *>(uintptr_t(object) + offset); }

// Where each thing goes. The same loop as in 0x5314c0, which adds up their value. Returns the height of all of them, or 0 without memory.
int arrange(const uint8_t *list) {
    void *const things = field<void *>(list, 0x60);
    const uintptr_t *const methods = field<const uintptr_t *>(things, 0);
    const int count = reinterpret_cast<int(__thiscall *)(void *)>(methods[2])(things);
    const auto look = reinterpret_cast<void(__thiscall *)(void *, int, const uint8_t **, int *, int *, int *, int *)>(methods[3]);
    int y = 0, rowHeight = 0, shown = 0;
    try {
        g_places.clear();
        for (int i = 0; i < count; ++i) {
            const uint8_t *image = nullptr;
            int unused[3]{}, pieces = 0;
            look(things, i, &image, &unused[0], &unused[1], &unused[2], &pieces);
            if (!image || pieces < 1) continue;
            int price = reinterpret_cast<int(__thiscall *)(void *, int)>(kPrice)(things, i);
            if (price > 1) price = int(double(price) * field<float>(list, 0x88));
            if (!price) continue;
            const int height = field<int16_t>(image, 10);
            if (const int column = shown % g_sideBySide) {      // the prices of a row stand on one line
                for (int k = 1; k <= column; ++k) g_places[g_places.size() - k].y += std::max(height - rowHeight, 0);
                g_places.push_back({i, column, y + std::max(rowHeight - height, 0)});
                rowHeight = std::max(rowHeight, height);
            } else {
                if (shown) y += rowHeight + kGap;
                g_places.push_back({i, 0, y});
                rowHeight = height;
            }
            ++shown;
        }
    } catch (const std::bad_alloc &) {
        return 0;
    }
    return 1 + (shown ? y + rowHeight + kGap : 0);
}

void __cdecl placeThing(uint8_t *frame) {
    if (!g_drawn.list) return;
    const int index = field<int>(frame, kFrameIndex);
    const auto place = std::lower_bound(g_places.begin(), g_places.end(), index, [](const Place &p, int i) { return p.index < i; });
    if (place == g_places.end() || place->index != index) return;
    const int shift = place->column * g_drawn.width;
    g_drawn.surface->left = g_drawn.left + shift;
    g_drawn.surface->right = g_drawn.left + shift + g_drawn.width;
    field<int>(frame, kFrameX) = g_drawn.x + shift;
    field<int>(frame, kFrameY) = place->y;
    // The game only compares the row of the mouse.
    const bool over = std::min(field<int>(g_drawn.list, 0x70) / g_drawn.width, g_sideBySide - 1) == place->column;
    field<int>(g_drawn.list, 0x74) = over ? g_drawn.mouseY : INT_MIN;
}

__declspec(naked) void onThing() {
    __asm {
        pushad
        lea eax, [esp + 32]
        push eax
        call placeThing
        add esp, 4
        popad
        mov ecx, [esp + 0x10]
        movsx edx, word ptr [ecx + 8]
        push kPlaceThingRest
        ret
    }
}

uint32_t __fastcall drawList(uint8_t *list, void *, Surface *surface, int x, int y, int *depth) {
    const auto original = reinterpret_cast<uint32_t(__thiscall *)(void *, Surface *, int, int, int *)>(kDrawList);
    const uint8_t *const window = field<uint8_t *>(list, 0x5c);
    const bool outer = g_sideBySide > 1 && window && (field<uint8_t *>(window, 0x74) == list || field<uint8_t *>(window, 0xc8) == list);
    // Below a cover the game draws nothing.
    if (!outer || (field<int>(list, 0x58) && field<int>(window, 0x100))) return original(list, surface, x, y, depth);
    const int height = arrange(list);
    if (!height) return original(list, surface, x, y, depth);
    const Surface before = *surface;
    g_drawn = {list, surface, before.left, (before.right - before.left) / g_sideBySide, x, field<int>(list, 0x74)};
    const uint32_t result = original(list, surface, x, y, depth);
    field<int>(list, 0x74) = g_drawn.mouseY;
    field<int>(list, 0x3c) = height;
    g_drawn.list = nullptr;
    *surface = before;
    return result;
}

// --- the pictures in HD -----------------------------------------------------------------------------------------

std::vector<std::shared_ptr<HdImage>> buildImages(ID3D11Device *device, const Part &part, const Tall &tall) {
    Pixels plain;
    plain.width = part.width + addedColumns(part);
    plain.height = part.height + g_more;
    plain.data.reserve(tall.colours.size());
    const auto pixel = [](const Colour &c) { return 0xff000000u | uint32_t(c.b + 0.5f) << 16 | uint32_t(c.g + 0.5f) << 8 | uint32_t(c.r + 0.5f); };
    for (const uint16_t p : tall.colours) plain.data.push_back(pixel(colourOf565(p)));
    ComPtr<ID3D11ShaderResourceView> view;
    Pixels whole, large;
    const auto pack = packImage(device, kBank, part.number);
    try {
        if (pack && pack->width == part.width && pack->height == part.height && renderPack(device, *pack, 0, 0, part.width * kScale, part.height * kScale, kScale, &whole)) {
            large.width = plain.width * kScale;
            large.height = plain.height * kScale;
            large.data.resize(size_t(large.width) * large.height);
            paintPart(part, kScale, [&](int x, int y) { return colourOf(whole.at(x, y)); },
                      [&](int y, const Line &line) { std::transform(line.begin(), line.end(), large.data.begin() + size_t(y) * large.width, pixel); });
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
    if (!g_available) {
        logLine("trade window as in the original, unknown game version");
        return;
    }
    bool columns = *reinterpret_cast<const uintptr_t *>(kDrawListSlot) == kDrawList;
    for (const uintptr_t call : kOuterBoxCalls) columns = columns && callMatches(call, kLoadLayout);
    columns = columns && replaceStart(kPlaceThing, kPlaceThingBytes, sizeof kPlaceThingBytes, reinterpret_cast<void *>(&onThing));
    for (const uintptr_t call : kOuterBoxCalls) columns = columns && redirectCall(call, kLoadLayout, reinterpret_cast<void *>(&loadOuterBox));
    g_columnsAvailable = columns && replaceSlot(kDrawListSlot, reinterpret_cast<void *>(&drawList));
    if (!g_columnsAvailable) logLine("lists of the trade window with one column, unknown game version");
}

bool tradeWindowAvailable() { return g_available; }
bool tradeColumnsAvailable() { return g_available && g_columnsAvailable; }

bool changeTradeCover(const uint32_t *arguments, uint32_t *changed) {
    if (!g_more && !g_wider) return false;
    if (arguments[-1] == kShowsList[std::size(kShowsList) - 1]) g_outerX = int(arguments[1]);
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
        for (int i = kCovers; i < kWideCovers; ++i)
            if (sum == kParts[i].sum) found = i;
        static bool said = false;
        if (found < 0 && !said) {
            said = true;
            logLine("an image as large as a cover of the trade window is not a known one");
        }
    }
    if (found < 0) return false;
    // Both lists have the same cover, two pixels from their corner.
    const int number = g_wider && int(arguments[1]) == g_outerX + 2 ? found + kWideCovers - kCovers : found;
    Tall &tall = g_tall[number];
    if (!tall.filled) tall.filled = enlarge(kParts[number], image, &tall);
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
