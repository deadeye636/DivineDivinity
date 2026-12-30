#include "game_windows.h"
#include "patch.h"
#include "settings.h"

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace {

// Addresses in div.exe 1.0.0.62, see docs/original-engine.md.
constexpr uintptr_t kLayers = 0x745454;             // layers of windows: array at +4, number at +8
constexpr uintptr_t kFindCall = 0x589b96, kFindWindow = 0x5270c0;
constexpr uintptr_t kHitCall = 0x4a29fe, kHitWindow = 0x527070;        // whether a visible window covers a position, for the bar by its shape
constexpr uintptr_t kMoveCall = 0x515835, kMoveItem = 0x507870, kMover = 0x658bf0;
constexpr uintptr_t kAgents = 0x658d50, kPlayerTable = 0x6098cc;
constexpr uintptr_t kCarryCall = 0x5220fb, kMayCarry = 0x517ba0, kGame = 0x658c04;   // the players are at +0x4b4
constexpr uintptr_t kMagic = 0x658c38;              // +0x18: inventory being pickpocketed, +0x1c and +0x20: an item gets chosen
constexpr uintptr_t kInventoryWindow = 0x6196c4, kToggleWindow = 0x618dd4, kTextBook = 0x618a84, kPictureBook = 0x618ac4;
// These are always there and never closed.
constexpr uintptr_t kStatusBar = 0x6192bc, kTargetInfo = 0x6195ec, kBasePlate = 0x60d134, kMinimap = 0x60d19c;
// Full-screen pages and the menu, each with the function that tells whether it shows. The key handler of the game asks the same.
constexpr uintptr_t kPages[][2] = {{0x659f44, 0x4780b0}, {0x659f18, 0x4738a0}, {0x659f50, 0x47a5b0}};
constexpr uintptr_t kFirstReader = 0x6592a8;        // takes the keys before the game if +0x30 is set
constexpr int kWindowLayer = 1, kStatusLayer = 2;

bool g_available = false;
WPARAM g_swallowed = 0;     // key we have used; its release and character belong to it

template <class T> T &at(uintptr_t address) { return *reinterpret_cast<T *>(address); }

struct Layer {
    uintptr_t entries = 0;
    int count = 0;
    bool visible = false;
    uintptr_t window(int i) const { return at<uint32_t>(entries + 12 * i); }     // the first one is on top
};

int layerCount() { return at<int>(kLayers + 8); }

Layer layer(int i) {
    if (i >= layerCount()) return {};
    const uintptr_t address = at<uint32_t>(at<uint32_t>(kLayers + 4) + 4 * i);
    return {at<uint32_t>(address + 4), at<int>(address + 8), at<int>(address + 0x38) != 0};
}

uintptr_t kind(uintptr_t window) { return at<uint32_t>(window); }

// Only the normal game: no menu, map, conversation, trade or question on top. Those treat the keys themselves.
bool playing() {
    if (!layer(kStatusLayer).visible) return false;
    for (const auto &[page, shows] : kPages) {
        const uint32_t object = at<uint32_t>(page);
        if (object && reinterpret_cast<bool(__thiscall *)(uint32_t)>(shows)(object)) return false;
    }
    if (at<uint32_t>(kFirstReader) && at<int>(at<uint32_t>(kFirstReader) + 0x30)) return false;
    for (int i = 0; i < layerCount(); ++i) {
        const Layer l = layer(i);
        for (int k = 0; k < l.count; ++k) {
            const uintptr_t known[] = {kStatusBar, kTargetInfo, kBasePlate, kMinimap, kInventoryWindow, kToggleWindow, kTextBook, kPictureBook};
            if (std::find(std::begin(known), std::end(known), kind(l.window(k))) == std::end(known)) return false;
        }
    }
    return true;
}

bool isBook(uintptr_t window) { return kind(window) == kTextBook || kind(window) == kPictureBook; }

// Books first: the game puts them below the inventory they were opened from.
bool closeTopmost() {
    const Layer l = layer(kWindowLayer);
    for (const bool books : {true, false})
        for (int i = 0; i < l.count; ++i) {
            const uintptr_t window = l.window(i);
            if (isBook(window) != books || kind(window) == kMinimap) continue;
            if (at<int>(window + 0x18)) continue;   // is closing already
            at<int>(window + 0x18) = 1;             // the game removes it with the next picture
            return true;
        }
    return false;
}

uintptr_t player() {
    const uintptr_t agents = at<uint32_t>(kAgents);
    if (!agents) return 0;
    const uintptr_t list = at<uint32_t>(agents + 0xc);
    for (int i = 0; i < at<int>(agents + 0x10); ++i) {
        const uintptr_t agent = at<uint32_t>(list + 4 * i);
        if (agent && at<uint32_t>(agent) == kPlayerTable) return at<uint32_t>(agent + 0x220) & 0x180 ? 0 : agent;    // not if dead
    }
    return 0;
}

// Asks like the game does after a click on an item. If it is too heavy, the hero says so.
bool mayCarry(uintptr_t inventory, int item) {
    const uintptr_t players = at<uint32_t>(at<uint32_t>(kGame) + 0x4b4), array = at<uint32_t>(inventory + 4);
    const uintptr_t record = at<uint32_t>(array) + item * at<uint32_t>(array + 8);
    return reinterpret_cast<int(__thiscall *)(uintptr_t, uint32_t, uint32_t, uintptr_t)>(kMayCarry)(
               players, at<uint32_t>(players + 0x14), at<uint32_t>(record + 8), record + 0x14) != 0;
}

// A click on an item does nothing in these cases either, or something else than taking it.
bool busy(uintptr_t hero, uint32_t inventory) {
    const uintptr_t action = at<uint32_t>(hero + 0x414), magic = at<uint32_t>(kMagic);
    if (action && at<int>(action + 8) && at<int>(action + 0x10) != 2) return true;
    return at<uint32_t>(magic + 0x18) == inventory || at<int>(magic + 0x1c) || at<int>(magic + 0x20);
}

// The routine the story uses to move an item to a figure. The hero gets it the same way as after a click.
void take(uint32_t inventory, uint32_t manager, int item, uint32_t owner) {
    uint32_t request[] = {inventory, uint32_t(item), owner | 0x80000000u, manager, uint32_t(-1), uint32_t(-1)};
    reinterpret_cast<void(__thiscall *)(uint32_t, uint32_t *, int)>(kMoveItem)(at<uint32_t>(kMover), request, 0);
}

// False if there is nothing to take: then the key keeps its meaning.
bool takeEverything() {
    const uintptr_t hero = player();
    if (!hero) return false;
    const Layer l = layer(kWindowLayer);
    for (int i = 0; i < l.count; ++i) {
        const uintptr_t window = l.window(i);
        if (kind(window) != kInventoryWindow || at<int>(window + 0x18)) continue;
        const uintptr_t source = at<uint32_t>(window + 0x30), inventory = source ? at<uint32_t>(source + 0x14) : 0;
        if (!inventory) continue;
        const uint32_t number = at<uint32_t>(inventory + 0x10), manager = at<uint32_t>(at<uint32_t>(inventory + 0x18) + 0x14);
        if (number == at<uint32_t>(hero + 0x240) && manager == at<uint32_t>(hero + 0x244)) continue;    // what the hero carries
        const int before = at<int>(inventory + 0xc);
        if (!before || busy(hero, number)) continue;
        for (int left = before; left > 0 && mayCarry(inventory, 0); --left) {
            take(number, manager, 0, at<uint16_t>(hero + 0x214));
            if (at<int>(inventory + 0xc) >= left) break;    // never expected
        }
        logLine("took %d of %d items from container %u", before - at<int>(inventory + 0xc), before, number);
        return true;
    }
    return false;
}

// Headings of three pages of the journal. The game centres the page, but keeps the heading at a fixed distance from the upper edge of the
// screen. That fits a page as high as the screen only.
constexpr uintptr_t kDrawLine = 0x55e9d0, kPageWidth = 0x4ae230;     // width of the page for a screen: 640, 800 or 1024
constexpr uintptr_t kHeadingCalls[] = {0x47aae8, 0x4805f8, 0x4835fe};

void __fastcall drawHeading(void *self, void *, int x, int y, int depth, int flags, int align) {
    using LineFn = void(__thiscall *)(void *, int, int, int, int, int);
    using WidthFn = int(__cdecl *)(int, int);
    const int screen = at<int>(0x64d9bc), page = reinterpret_cast<WidthFn>(kPageWidth)(at<int>(0x64d9b8), screen) * 3 / 4;
    reinterpret_cast<LineFn>(kDrawLine)(self, x, y + std::max(0, (screen - page) / 2), depth, flags, align);
}

// Every time its window becomes active the game switches to 640x480 and back, to get its full screen again. Ours never loses it. The
// switch takes time, and in a cutscene the world stays black after it. The game itself skips it when it runs in a window.
constexpr uintptr_t kSwitchesMode = 0x40cb4a, kAfterSwitch = 0x40cc2e;
constexpr uint8_t kSwitchCode[] = {0x0f, 0x85, 0xde, 0x00, 0x00, 0x00};   // jne kAfterSwitch

} // namespace

void startGameWindows() {
    if (g_available) return;
    if (!replaceStart(kSwitchesMode, kSwitchCode, sizeof kSwitchCode, reinterpret_cast<void *>(kAfterSwitch))) logLine("switch of the display mode not found");
    for (const uintptr_t call : kHeadingCalls)
        if (!redirectCall(call, kDrawLine, reinterpret_cast<void *>(&drawHeading))) logLine("heading at %x not found", static_cast<unsigned>(call));
    g_available = callMatches(kFindCall, kFindWindow) && callMatches(kMoveCall, kMoveItem) &&
                  callMatches(kCarryCall, kMayCarry) && callMatches(kHitCall, kHitWindow);
    logLine(g_available ? "window shortcuts available" : "no window shortcuts, unknown game version");
}

bool freePlace(const RECT &place) {
    if (!g_available || !layer(kStatusLayer).visible) return false;
    for (int i = 0; i < layerCount(); ++i) {
        const Layer l = layer(i);
        for (int k = 0; l.visible && k < l.count; ++k) {
            const uintptr_t window = l.window(k);
            if (kind(window) == kStatusBar || kind(window) == kBasePlate) continue;     // as wide as the picture
            const int x = at<int>(l.entries + 12 * k + 4), y = at<int>(l.entries + 12 * k + 8);
            const RECT area{x, y, x + at<int>(window + 8), y + at<int>(window + 0xc)};
            RECT common;
            if (IntersectRect(&common, &area, &place)) return false;
        }
    }
    return true;
}

bool underWindow(POINT position) {
    return g_available && reinterpret_cast<int(__thiscall *)(uintptr_t, int, int)>(kHitWindow)(kLayers, position.x, position.y) != 0;
}

bool normalGame() { return g_available && playing(); }

bool gameWindowMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    if (!g_available) return false;
    if (g_swallowed && message == WM_KEYUP && wParam == g_swallowed) {
        g_swallowed = 0;
        return true;
    }
    if (message == WM_CHAR) return g_swallowed != 0;    // both keys make a character
    if (message != WM_KEYDOWN) return false;
    if (lParam & (1 << 30)) return g_swallowed == wParam;   // held down
    g_swallowed = 0;
    const bool close = wParam == VK_ESCAPE && g_settings.escCloses;
    const bool take = g_settings.takeAllKey && wParam == static_cast<WPARAM>(g_settings.takeAllKey);
    if ((!close && !take) || !playing()) return false;
    if (!(close ? closeTopmost() : takeEverything())) return false;
    g_swallowed = wParam;
    return true;
}
