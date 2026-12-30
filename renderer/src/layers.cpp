#include "autosave.h"
#include "cheats.h"
#include "dusk_light.h"
#include "flames.h"
#include "game_windows.h"
#include "hd_images.h"
#include "hd_world.h"
#include "layers.h"
#include "journal.h"
#include "main_menu.h"
#include "map_zoom.h"
#include "motion.h"
#include "patch.h"
#include "presenter.h"
#include "settings.h"
#include "trade_window.h"
#include "skills.h"
#include "videos.h"
#include "weather.h"
#include "window_parts.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

void *glowTargets[4];

namespace {

// Fixed addresses in div.exe 1.0.0.62; the image has no relocations.
constexpr uintptr_t kScreenWidth = 0x64d9b8, kScreenHeight = 0x64d9bc;
constexpr uintptr_t kHalfWidth = 0x6ddd20, kHalfHeight = 0x6ddd1c;
constexpr uintptr_t kGame = 0x658c04;        // object with the camera at +0x4a0 and +0x4a4; its first field is the mouse
constexpr uintptr_t kSprites = 0x658be4;     // sorted sprites: camera at +0x14, +0x18, area under the mouse from +0x30
constexpr uintptr_t kWorldCells = 0x75182c;  // loaded part of the world: size in cells at +4, +8, origin at +0x3c, +0x40
constexpr uintptr_t kDrawWorld = 0x4a9df0;
constexpr uintptr_t kAddName = 0x4f1a50;     // puts the name of a thing into the list that is drawn on top of the interface
constexpr uintptr_t kPlateSlot = 0x619e9c, kDrawPlate = 0x530a00, kAgents = 0x658d50;    // text over a character, part of the interface

// Offsets in slash4.dll of the same release.
constexpr uint32_t kContainerVtable = 0x46814;
constexpr uint32_t kFinishSprites = 0x271b0, kDrawSprites = 0x26130; // both work on the sprite list at container +0x18

constexpr int kSlots = 70;
// Number of arguments per method, read from the ret instructions of slash4.dll.
constexpr uint8_t kArguments[kSlots] = {1, 0, 0, 0, 0, 0, 2, 8, 21, 3, 8, 0, 3, 10, 8, 1, 1, 1, 1, 1, 1, 1, 1, 1, 4, 1, 1, 3,
                                        1, 1, 1, 4, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 2, 1, 1, 0, 1, 1, 3, 5, 0, 0,
                                        4, 4, 4, 4, 2, 0, 1, 1, 1, 4, 5, 0, 1, 2};
constexpr int slot(int offset) { return offset / 4; }

using GetInfoFn = void *(__cdecl *)(int);
using ApplyFn = int(__cdecl *)(const int *);
using InitFn = int(__cdecl *)(void *, void *, int);
using StartFrameFn = int(__cdecl *)(int);

struct Copy {
    HMODULE module = nullptr;
    GetInfoFn getInfo = nullptr;
    uint8_t *container() const { return static_cast<uint8_t *>(getInfo(0)); }
};

Copy g_copies[kInstances];
SurfaceView g_surfaces[kInstances];
bool g_supported = false, g_split = false, g_inWorld = false;
bool g_worldDrawn = false;      // in this picture, whether apart from the interface or not
bool g_wideMenu = false;        // the main menu or the loading screen fills this picture
bool g_wideJournal = false;     // a page of the journal or the map does
bool g_worldMissing = false;    // the main picture holds the interface only, also after it was shown
double g_zoom = 1.0;            // of the world compared with the interface
double g_playerZoom = 1.0;      // compared with the usual view
SIZE g_worldSize{};
POINT g_worldOffset{};          // camera of the world picture minus camera of the game
uint32_t g_vtable[kSlots + 1];  // for the game's container; element 0 is the type information
std::vector<uint32_t> g_settingsSeen[kSlots]; // last arguments of every setting, for copies created later

// A smaller interface means a larger picture. The world must not show more because of that.
double viewFactor() { return g_settings.viewHeight / double(kUsualHeight); }

template <class T> T &at(uintptr_t address) { return *reinterpret_cast<T *>(address); }
int &cameraX() { return at<int>(at<uint32_t>(kGame) + 0x4a0); }
int &cameraY() { return at<int>(at<uint32_t>(kGame) + 0x4a4); }

const char *const kGlowNames[] = {"DllSlashedGlowDrawLine", "DllSlashedGlowDrawRect", "DllSlashedGlowDrawSquare",
                                  "DllSlashedGlowDrawQuad"};
void *g_glow[kInstances][4];

void selectGlow(Instance which) {
    for (int i = 0; i < 4; ++i) {
        if (!g_glow[which][i]) g_glow[which][i] = GetProcAddress(g_copies[which].module, kGlowNames[i]);
        glowTargets[i] = g_glow[which][i];
    }
}


void enterWorld();
void leaveWorld();

// --- calling the original ----------------------------------------------------------------------------------------

uint32_t __cdecl invoke(uint32_t function, void *self, const uint32_t *arguments, int count) {
    uint32_t result;
    __asm {
        push esi
        push edi
        mov ecx, count
        mov edx, ecx
        shl edx, 2
        sub esp, edx
        mov edi, esp
        mov esi, arguments
        cld
        rep movsd
        mov ecx, self
        call function
        mov result, eax
        pop edi
        pop esi
    }
    return result;
}

uint32_t method(const Copy &copy, int s) { return reinterpret_cast<uint32_t>(copy.module) + kContainerVtable + s * 4; }

uint32_t forward(Instance which, int s, const uint32_t *arguments) {
    const Copy &copy = g_copies[which];
    return invoke(*reinterpret_cast<uint32_t *>(method(copy, s)), copy.container(), arguments, kArguments[s]);
}

// Interface pictures have no floor below them; drawing the empty floor would paint over them.
void spritesOnly(Instance which, uint32_t offset, uint32_t *argument) {
    const Copy &copy = g_copies[which];
    void *sprites = *reinterpret_cast<void **>(copy.container() + 0x18);
    invoke(reinterpret_cast<uint32_t>(copy.module) + offset, sprites, argument, argument ? 1 : 0);
}

uint32_t videoMemory(Instance which) { return reinterpret_cast<uint32_t>(g_copies[which].getInfo(3)); }

// Slots that draw or submit something for this picture only, among them the lights (+0x44 to +0x5c, +0x68) and functions the
// renderer calls back while drawing (+0x6c). Their arguments must not be kept: they point to objects of the game. The
// others are settings that every copy needs.
bool perFrame(int s) {
    switch (s * 4) {
    case 0x00: case 0x04: case 0x08: case 0x0c: case 0x10: case 0x14: case 0x18: case 0x1c: case 0x20: case 0x24:
    case 0x28: case 0x2c: case 0x30: case 0x34: case 0x38: case 0x3c: case 0x40: case 0x44: case 0x48: case 0x4c:
    case 0x50: case 0x54: case 0x58: case 0x5c: case 0x60: case 0x64: case 0x68: case 0x6c: return true;
    default: return false;
    }
}

// Slots that read or change the memory of explored places. The world picture shares it, see shareExplored.
bool explored(int s) { return s * 4 >= 0xd4 && s * 4 <= 0xec; }

uint32_t __cdecl dispatch(int s, const uint32_t *arguments) {
    uint32_t changed[1 + kImageArguments];      // the return address lies before the arguments
    if (s * 4 == 0x28 && !g_inWorld &&
        (changeTradeCover(arguments, changed + 1) ||
         (!g_split && (changeMenuImage(arguments, arguments[-1], changed + 1, &g_wideMenu) || changeJournalImage(arguments, arguments[-1], changed + 1, &g_wideJournal))))) {
        changed[0] = arguments[-1];
        arguments = changed + 1;
    }
    if (explored(s)) return forward(kMain, s, arguments);
    if (!perFrame(s)) {
        if (kArguments[s]) g_settingsSeen[s].assign(arguments, arguments + kArguments[s]);
        const uint32_t result = forward(kMain, s, arguments);
        if (g_copies[kWorld].module)
            for (Instance i : {kWhite, kWorld}) forward(i, s, arguments);
        return result;
    }
    if (s * 4 == 0x28 && !g_inWorld) noteInterface(arguments, arguments[-1]);  // below them lies the return address
    if (!g_split) {     // menus and loading pictures
        const uint32_t result = forward(kMain, s, arguments);
        if (s * 4 == 0x3c) recordInterface({at<int>(kScreenWidth), at<int>(kScreenHeight)});
        return result;
    }

    switch (s * 4) {
    case 0x18:   // start of the picture with the camera position
        if (g_inWorld)
            for (Instance i : {kMain, kWhite}) forward(i, s, arguments);
        return forward(kWorld, s, arguments);
    case 0x2c:   // all sprites are submitted
        for (Instance i : {kMain, kWhite}) spritesOnly(i, kFinishSprites, nullptr);
        takeFog(static_cast<uint8_t *>(g_copies[kWorld].container()));
        return forward(kWorld, s, arguments);
    case 0x3c: { // draw into the given video memory
        for (Instance i : {kMain, kWhite}) {
            uint32_t target = videoMemory(i);
            spritesOnly(i, kDrawSprites, &target);
        }
        const SurfaceView picture = surfaceOf(kMain);
        recordInterface({picture.width, picture.height});
        // Effects called back from here read the camera and draw glowing shapes.
        const uint32_t target = videoMemory(kWorld);
        const bool outside = !g_inWorld;
        if (outside) enterWorld();
        auto *const container = g_copies[kWorld].container();
        takeLines(container);
        const uint32_t result = forward(kWorld, s, &target);
        endLines();
        const SurfaceView whole = surfaceOf(kWorld);
        followMotion(gameTicks(), {cameraX(), cameraY()});
        followTiles({cameraX(), cameraY()}, {whole.width, whole.height});
        recordScene(g_copies[kWorld].container(), {cameraX(), cameraY()});
        if (outside) leaveWorld();
        return result;
    }
    case 0x40: { // blended effects on top
        uint32_t result = 0;
        for (Instance i : {kMain, kWhite, kWorld}) {
            const uint32_t target = videoMemory(i);
            result = forward(i, s, &target);
        }
        return result;
    }
    case 0x1c: case 0x20: case 0x44: case 0x48: case 0x4c: case 0x50: case 0x54: case 0x58: case 0x5c: case 0x60:
    case 0x64: case 0x68: case 0x6c:
        return forward(kWorld, s, arguments);
    default:
        if (g_inWorld) return forward(kWorld, s, arguments);
        forward(kWhite, s, arguments);
        return forward(kMain, s, arguments);
    }
}

void put32(uint8_t *&p, uint32_t v) { memcpy(p, &v, 4); p += 4; }

bool buildVtable() {
    auto *code = static_cast<uint8_t *>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!code) return false;
    g_vtable[0] = *reinterpret_cast<uint32_t *>(method(g_copies[kMain], -1));
    for (int s = 0; s < kSlots; ++s) {
        g_vtable[s + 1] = reinterpret_cast<uint32_t>(code);
        *code++ = 0x8D; *code++ = 0x44; *code++ = 0x24; *code++ = 0x04;  // lea eax, [esp+4]
        *code++ = 0x50;                                                  // push eax
        *code++ = 0x68; put32(code, s);                                  // push slot
        *code++ = 0xE8;                                                  // call dispatch
        put32(code, reinterpret_cast<uint32_t>(&dispatch) - reinterpret_cast<uint32_t>(code) - 4);
        *code++ = 0x83; *code++ = 0xC4; *code++ = 0x08;                  // add esp, 8
        *code++ = 0xC2; *code++ = static_cast<uint8_t>(kArguments[s] * 4); *code++ = 0; // ret n
    }
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    return true;
}

// --- copies of the renderer --------------------------------------------------------------------------------------

LoadInstance g_load;

bool addCopy(Instance which) {
    Copy copy;
    copy.module = g_load(which);
    if (!copy.module) return false;
    copy.getInfo = reinterpret_cast<GetInfoFn>(GetProcAddress(copy.module, "DllSlashedGetInfo"));
    const auto init = reinterpret_cast<InitFn>(GetProcAddress(copy.module, "DllSlashedInit"));
    // Windowed copies accept any size and do not write the settings file.
    if (!copy.getInfo || !init || !init(GetModuleHandleA(nullptr), nullptr, 1)) {
        logLine("renderer copy %d did not start", which);
        return false;
    }
    g_copies[which] = copy;
    return true;
}

// The renderer remembers which places the player has explored. Only the main copy knows them all, so the world copy uses its
// memory, and gets its own back before it is taken down.
void *g_ownExplored = nullptr;

uint8_t *darkness(Instance which) { return *reinterpret_cast<uint8_t **>(g_copies[which].container() + 0x1c); }
void *&exploredPlaces(Instance which) { return *reinterpret_cast<void **>(darkness(which) + 0x4054); }

void shareExplored() {
    // Whether unexplored places are dark at all. The story switches it with a method (+0xac), but it may also change in the main
    // copy alone, and then the world picture would show what the player must not see.
    memcpy(darkness(kWorld) + 0x14068, darkness(kMain) + 0x14068, 4);
    void *&places = exploredPlaces(kWorld), *shared = exploredPlaces(kMain);
    if (places == shared) return;
    if (!g_ownExplored) g_ownExplored = places;
    places = shared;
}

void returnExplored() {
    if (g_ownExplored) exploredPlaces(kWorld) = g_ownExplored;
    g_ownExplored = nullptr;
}

bool resizeCopy(Instance which, int width, int height) {
    const Copy &copy = g_copies[which];
    int settings[13];
    memcpy(settings, copy.getInfo(5), sizeof settings);
    if (settings[3] == width && settings[4] == height && copy.getInfo(0)) return true;
    if (which == kWorld) returnExplored();
    settings[3] = width;
    settings[4] = height;
    settings[5] = 0;
    const auto apply = reinterpret_cast<ApplyFn>(GetProcAddress(copy.module, "DllSlashedInternalApplyConfiguration"));
    if (!apply || !apply(settings) || !copy.getInfo(0)) {
        logLine("renderer copy %d refused %dx%d, no zoom from now on", which, width, height);
        g_copies[kWorld] = {};   // the copy has no container any more
        g_zoom = 1.0;            // without touching the saved value
        return false;
    }
    for (int s = 0; s < kSlots; ++s)
        if (!g_settingsSeen[s].empty()) forward(which, s, g_settingsSeen[s].data());
    return true;
}

// --- changes in the game -----------------------------------------------------------------------------------------

struct Saved { uint32_t returnAddress; int x, y, cameraX, cameraY; };
Saved g_calls[8];
int g_depth = 0;

// While the game looks for what is under the mouse, the camera moves so that mouse + camera is the place shown there. The
// mouse itself stays, for the interface and for scrolling at the edge.
// Place in the unzoomed view that is shown at a position of the picture, the same calculation as in the shader.
int shownPlace(int position, int size) {
    return static_cast<int>(std::floor(size / 2.0 + (position + 0.5 - size / 2.0) / g_zoom));
}

// The other way round: where a place of the unzoomed view is shown in the picture.
int zoomedPlace(int position, int size) {
    return static_cast<int>(std::floor(size / 2.0 + (position + 0.5 - size / 2.0) * g_zoom));
}

void shiftCamera(uint32_t returnAddress, bool readMouse) {
    Saved &saved = g_calls[g_depth++ & 7];
    saved = {returnAddress, 0, 0, 0, 0};
    if (g_depth != 1 || g_zoom == 1.0 || !at<uint32_t>(kGame) || !at<uint32_t>(kWorldCells)) return;
    const uint32_t mouse = at<uint32_t>(at<uint32_t>(kGame));
    if (!mouse) return;
    POINT p{at<int>(mouse + 0x20), at<int>(mouse + 0x24)};
    if (readMouse) mousePosition(&p);
    saved.x = shownPlace(p.x, at<int>(kScreenWidth)) - p.x;
    saved.y = shownPlace(p.y, at<int>(kScreenHeight)) - p.y;
    saved.cameraX = cameraX() += saved.x;
    saved.cameraY = cameraY() += saved.y;
}

void __cdecl beforeMouseCall(uint32_t returnAddress) { shiftCamera(returnAddress, false); }
// For the function that reads the new mouse position itself, before it uses it.
void __cdecl beforeMouseUpdate(uint32_t returnAddress) { shiftCamera(returnAddress, true); }

uint32_t __cdecl afterMouseCall() {
    const Saved &saved = g_calls[--g_depth & 7];
    // A scripted camera or the one following the player may have been set in between; that position stays.
    if ((saved.x || saved.y) && cameraX() == saved.cameraX && cameraY() == saved.cameraY) {
        cameraX() -= saved.x;
        cameraY() -= saved.y;
    }
    return saved.returnAddress;
}

// Switches the game between the size and camera of the interface and those of the larger or smaller world picture.
struct { int width, height, halfWidth, halfHeight; } g_interface;

void enterWorld() {
    g_interface = {at<int>(kScreenWidth), at<int>(kScreenHeight), at<int>(kHalfWidth), at<int>(kHalfHeight)};
    at<int>(kScreenWidth) = g_worldSize.cx;
    at<int>(kScreenHeight) = g_worldSize.cy;
    at<int>(kHalfWidth) = g_worldSize.cx / 2;
    at<int>(kHalfHeight) = g_worldSize.cy / 2;
    cameraX() += g_worldOffset.x;
    cameraY() += g_worldOffset.y;
    g_inWorld = true;
    selectGlow(kWorld);
    linesInWorld(videoMemory(kWorld));
}

void leaveWorld() {
    g_inWorld = false;
    selectGlow(kMain);
    linesInWorld(0);
    cameraX() -= g_worldOffset.x;
    cameraY() -= g_worldOffset.y;
    at<int>(kScreenWidth) = g_interface.width;
    at<int>(kScreenHeight) = g_interface.height;
    at<int>(kHalfWidth) = g_interface.halfWidth;
    at<int>(kHalfHeight) = g_interface.halfHeight;
}

// The game works out the places of the names shown with Alt while it draws the world, but the texts get into the interface.
int __cdecl addName(void *list, int x, int y, uint32_t colour, float a, float b, float c, int d, const char *format, const char *text) {
    bool outside = false;
    if (g_inWorld) {
        x = zoomedPlace(x + g_worldOffset.x, g_interface.width);
        y = zoomedPlace(y + g_worldOffset.y, g_interface.height);
        // All three callers keep the sprite in the same local variable, behind their ten arguments.
        const uint32_t sprite = at<uint32_t>(reinterpret_cast<uintptr_t>(_AddressOfReturnAddress()) + 4 + 0x28 + 0x18);
        const int *area = &at<int>(sprite + 0x40);     // left, top, right, bottom
        outside = zoomedPlace(area[2] + g_worldOffset.x, g_interface.width) < 0 || zoomedPlace(area[0] + g_worldOffset.x, g_interface.width) >= g_interface.width ||
                  zoomedPlace(area[3] + g_worldOffset.y, g_interface.height) < 0 || zoomedPlace(area[1] + g_worldOffset.y, g_interface.height) >= g_interface.height;
    }
    const int index = reinterpret_cast<int(__cdecl *)(void *, int, int, uint32_t, float, float, float, int, const char *, const char *)>(kAddName)(
        list, x, y, colour, a, b, c, d, format, text);
    // The world picture reaches a little beyond the screen, and the game would move the names from there to the edge. So the entry is given back at once.
    if (outside && index >= 0) {
        const uint32_t entry = at<uint32_t>(at<uint32_t>(reinterpret_cast<uintptr_t>(list)) + 4 * index);
        at<int>(entry + 0x24) = 0;
        at<int>(entry + 0xc) = at<int>(entry + 0x10) = -1;     // width and height, so the mouse does not find it either
    }
    return index;
}

// The text stands at the feet of the character, moved up by its height. Its size stays that of the interface.
void __fastcall drawPlate(uint32_t plate, int, uint32_t container, int x, int y, int *depth) {
    if (g_split && !g_inWorld) {
        const uint32_t agent = at<uint32_t>(at<uint32_t>(at<uint32_t>(kAgents) + 0xc) + 4 * at<int>(plate + 0x50));
        const int feetX = at<int>(agent + 4) + at<int>(agent + 0x1c) - cameraX(), feetY = at<int>(agent + 8) + at<int>(agent + 0x20) - cameraY();
        x += zoomedPlace(feetX, at<int>(kScreenWidth)) - feetX;
        y += zoomedPlace(feetY, at<int>(kScreenHeight)) - feetY;
    }
    reinterpret_cast<void(__thiscall *)(uint32_t, uint32_t, int, int, int *)>(kDrawPlate)(plate, container, x, y, depth);
}

uint32_t g_interfaceReturn, g_partReturn, g_spritesReturn;
bool g_interfaceSwitched, g_partSwitched;

void __cdecl beforeInterface(uint32_t returnAddress) {
    g_interfaceReturn = returnAddress;
    g_interfaceSwitched = g_inWorld;
    if (g_interfaceSwitched) leaveWorld();
}
uint32_t __cdecl afterInterface() {
    if (g_interfaceSwitched) enterWorld();
    return g_interfaceReturn;
}
void __cdecl beforeWorldPart(uint32_t returnAddress) {
    g_partReturn = returnAddress;
    g_partSwitched = g_split && !g_inWorld;
    if (g_partSwitched) enterWorld();
}
uint32_t __cdecl afterWorldPart() {
    if (g_partSwitched) leaveWorld();
    return g_partReturn;
}

// The game notes which sprites lie under the mouse while it collects and draws them. The area is compared with positions in
// the world picture, so it has to be the place shown under the mouse there.
int g_mouseArea[4];
int *mouseArea() { return &at<int>(at<uint32_t>(kSprites) + 0x30); } // left, right, top, bottom

void moveMouseArea(int width, int height) {
    int *area = mouseArea();
    memcpy(g_mouseArea, area, sizeof g_mouseArea);
    const int x = shownPlace(area[0], width) - g_worldOffset.x, y = shownPlace(area[2], height) - g_worldOffset.y;
    area[1] += x - area[0];
    area[3] += y - area[2];
    area[0] = x;
    area[2] = y;
}

void __cdecl beforeSprites(uint32_t returnAddress) {
    g_spritesReturn = returnAddress;
    if (!g_split) return;
    enterWorld();
    at<int>(at<uint32_t>(kSprites) + 0x14) += g_worldOffset.x;
    at<int>(at<uint32_t>(kSprites) + 0x18) += g_worldOffset.y;
}
uint32_t __cdecl afterSprites() {
    if (g_split) {
        at<int>(at<uint32_t>(kSprites) + 0x14) -= g_worldOffset.x;
        at<int>(at<uint32_t>(kSprites) + 0x18) -= g_worldOffset.y;
        leaveWorld();
        memcpy(mouseArea(), g_mouseArea, sizeof g_mouseArea);
    }
    return g_spritesReturn;
}

// The game reads the main picture for screenshots and for dynamic\shot.xxx, so it gets world and interface together for that
// moment.
std::vector<WORD> g_interfacePixels, g_worldPixels;
uint32_t g_screenshotReturn;

void __cdecl beforeScreenshot(uint32_t returnAddress) {
    g_screenshotReturn = returnAddress;
    g_interfacePixels.clear();
    if (!g_worldMissing) return;
    const SurfaceView top = surfaceOf(kMain), white = surfaceOf(kWhite), world = surfaceOf(kWorld);
    g_interfacePixels.assign(top.pixels, top.pixels + size_t(top.width) * top.height);
    g_worldPixels.assign(world.pixels, world.pixels + size_t(world.width) * world.height);
    if (g_copies[kWorld].module) drawTakenLines(g_glow[kWorld][0], videoMemory(kWorld));
    for (int y = 0; y < top.height; ++y) {
        const int fromY = shownPlace(y, top.height) - g_worldOffset.y;
        for (int x = 0; x < top.width; ++x) {
            const size_t i = size_t(y) * top.width + x;
            const int fromX = shownPlace(x, top.width) - g_worldOffset.x;
            if (fromX < 0 || fromY < 0 || fromX >= world.width || fromY >= world.height) continue;
            const int c = top.pixels[i], w = world.pixels[size_t(fromY) * world.width + fromX];
            const int open = std::clamp(((white.pixels[i] >> 5) & 63) - ((c >> 5) & 63), 0, 63);
            const int r = std::min(31, (c >> 11) + (w >> 11) * open / 63);
            const int g = std::min(63, ((c >> 5) & 63) + ((w >> 5) & 63) * open / 63);
            const int b = std::min(31, (c & 31) + (w & 31) * open / 63);
            top.pixels[i] = static_cast<WORD>(r << 11 | g << 5 | b);
        }
    }
    std::copy(g_worldPixels.begin(), g_worldPixels.end(), world.pixels);
}

uint32_t __cdecl afterScreenshot() {
    if (!g_interfacePixels.empty()) std::copy(g_interfacePixels.begin(), g_interfacePixels.end(), surfaceOf(kMain).pixels);
    return g_screenshotReturn;
}

// Calls a function between `before` and `after` with its arguments in place, whatever its convention. A macro, because
// inline assembly does not accept template values.
#define WRAP_CALL(name, address, before, after)                                                                                  \
    __declspec(naked) void name() {                                                                                     \
        __asm push ecx                                                                                                  \
        __asm push edx                                                                                                  \
        __asm push dword ptr [esp + 8]                                                                                  \
        __asm call before                                                                                               \
        __asm add esp, 4                                                                                                \
        __asm pop edx                                                                                                   \
        __asm pop ecx                                                                                                   \
        __asm add esp, 4 /* our return address is remembered */                                                         \
        __asm mov eax, address                                                                                          \
        __asm call eax                                                                                                  \
        __asm push eax /* room for the return address */                                                                \
        __asm push eax                                                                                                  \
        __asm push edx                                                                                                  \
        __asm call after                                                                                                \
        __asm mov [esp + 8], eax                                                                                        \
        __asm pop edx                                                                                                   \
        __asm pop eax                                                                                                   \
        __asm ret                                                                                                       \
    }
WRAP_CALL(mouseCall4a25e0, 0x4a25e0, beforeMouseUpdate, afterMouseCall)
WRAP_CALL(mouseCall4a6360, 0x4a6360, beforeMouseCall, afterMouseCall)
WRAP_CALL(mouseCall4a7480, 0x4a7480, beforeMouseCall, afterMouseCall)
WRAP_CALL(mouseCall4a81d0, 0x4a81d0, beforeMouseCall, afterMouseCall)
WRAP_CALL(mouseCall4cdb70, 0x4cdb70, beforeMouseCall, afterMouseCall)
WRAP_CALL(screenshotCall4a9600, 0x4a9600, beforeScreenshot, afterScreenshot)
WRAP_CALL(screenshotCall4a9350, 0x4a9350, beforeScreenshot, afterScreenshot)
WRAP_CALL(screenshotCall4a9690, 0x4a9690, beforeScreenshot, afterScreenshot)
WRAP_CALL(mouseCall4a8320, 0x4a8320, beforeMouseCall, afterMouseCall)
WRAP_CALL(mouseCall505bc0, 0x505bc0, beforeMouseCall, afterMouseCall)
WRAP_CALL(interfaceCall526f10, 0x526f10, beforeInterface, afterInterface)
WRAP_CALL(interfaceCall4a9be0, 0x4a9be0, beforeInterface, afterInterface)
WRAP_CALL(worldCall4c72b0, 0x4c72b0, beforeWorldPart, afterWorldPart)
WRAP_CALL(worldCall4ccc20, 0x4ccc20, beforeWorldPart, afterWorldPart)
WRAP_CALL(worldCall4a9f50, 0x4a9f50, beforeWorldPart, afterWorldPart)
WRAP_CALL(worldCall4a9d60, 0x4a9d60, beforeWorldPart, afterWorldPart)
WRAP_CALL(worldCall4f5540, 0x4f5540, beforeWorldPart, afterWorldPart)

WRAP_CALL(spritesCall547000, 0x547000, beforeSprites, afterSprites)

void __cdecl drawWorld();

struct Redirect { uintptr_t site, target; void(__cdecl *replacement)(); };
const Redirect kRedirects[] = {
    {0x4ab561, kDrawWorld, &drawWorld},
    {0x4a5392, kAddName, reinterpret_cast<void(__cdecl *)()>(&addName)},
    {0x4a548f, kAddName, reinterpret_cast<void(__cdecl *)()>(&addName)},
    {0x4a54d6, kAddName, reinterpret_cast<void(__cdecl *)()>(&addName)},
    {0x4ab571, 0x547000, &spritesCall547000},
    // Stacks the layers of a figure into one image.
    {0x50abfa, 0x557dd0, reinterpret_cast<void(__cdecl *)()>(&stackLayers)},
    // Applies effects to an image of the world. Two more calls are for the interface.
    {0x44a614, 0x4903a0, reinterpret_cast<void(__cdecl *)()>(&applyEffects)},
    {0x59e730, 0x4903a0, reinterpret_cast<void(__cdecl *)()>(&applyEffects)},
    // Cuts an image to the shape of another one, for buttons of the interface.
    {0x45ac99, 0x559340, reinterpret_cast<void(__cdecl *)()>(&cutImage)},
    {0x45ad51, 0x559340, reinterpret_cast<void(__cdecl *)()>(&cutImage)},
    {0x45ae09, 0x559340, reinterpret_cast<void(__cdecl *)()>(&cutImage)},
    {0x45aec1, 0x559340, reinterpret_cast<void(__cdecl *)()>(&cutImage)},
    // The interface is drawn in the middle of the world.
    {0x4a40d5, 0x526f10, &interfaceCall526f10},
    // The sign for the pause, at the upper edge. In the larger picture of the world it would lie outside the part shown.
    {0x4a9f1c, 0x4a9be0, &interfaceCall4a9be0},
    // Further parts of the world, drawn after it with the camera position.
    {0x4ab5a9, 0x4c72b0, &worldCall4c72b0}, {0x4ab5d7, 0x4ccc20, &worldCall4ccc20}, {0x4ab659, 0x4a9f50, &worldCall4a9f50},
    {0x4ab65e, 0x4a9d60, &worldCall4a9d60}, {0x4ab678, 0x4f5540, &worldCall4f5540},
    {0x4ab6ce, 0x4a9600, &screenshotCall4a9600},
    {0x40cf30, 0x4a9350, &screenshotCall4a9350}, {0x48ab91, 0x4a9350, &screenshotCall4a9350},
    {0x4aa1b7, 0x4a9350, &screenshotCall4a9350}, {0x512b8f, 0x4a9350, &screenshotCall4a9350},
    {0x51fba3, 0x4a9350, &screenshotCall4a9350}, {0x40cf49, 0x4a9690, &screenshotCall4a9690},
    {0x48abaa, 0x4a9690, &screenshotCall4a9690}, {0x4aa1d0, 0x4a9690, &screenshotCall4a9690},
    {0x512ba8, 0x4a9690, &screenshotCall4a9690}, {0x51fbbc, 0x4a9690, &screenshotCall4a9690},
    // The known places that add the mouse position to the camera.
    {0x4a8fb5, 0x4a6360, &mouseCall4a6360}, {0x4a9016, 0x4a81d0, &mouseCall4a81d0}, {0x4a903a, 0x4a7480, &mouseCall4a7480},
    {0x4ab593, 0x4cdb70, &mouseCall4cdb70},
    {0x4aa6a5, 0x4a25e0, &mouseCall4a25e0}, {0x4aaa78, 0x4a25e0, &mouseCall4a25e0}, {0x4aad76, 0x4a25e0, &mouseCall4a25e0},
    {0x4ab612, 0x4a25e0, &mouseCall4a25e0}, {0x4a8fc4, 0x4a8320, &mouseCall4a8320}, {0x4ab51e, 0x505bc0, &mouseCall505bc0}};

// Size of the world picture for the current zoom, limited to the part of the world the game has loaded.
bool prepareWorld(int width, int height) {
    const uint32_t cells = at<uint32_t>(kWorldCells);
    if (!cells) return false;
    const int left = at<int>(cells + 0x3c), top = at<int>(cells + 0x40);
    const int loadedWidth = at<int>(cells + 4) * 64, loadedHeight = at<int>(cells + 8) * 64;
    // Two pixels more than needed on each side, for the smooth borders, and the longest step of smooth motion.
    const int spare = 4 + (hdEnabled() && effectsEnabled() && g_settings.smoothMotion ? 48 : 0);
    int w = (static_cast<int>(std::ceil(width / g_zoom)) + spare + 7) & ~7;
    int h = (static_cast<int>(std::ceil(height / g_zoom)) + spare + 1) & ~1;
    w = std::min(w, (loadedWidth - 64) & ~7);
    h = std::min(h, (loadedHeight - 64) & ~1);
    if (w < 64 || h < 64) return false;
    if (w != g_worldSize.cx || h != g_worldSize.cy) {
        if (!resizeCopy(kWorld, w, h)) return false;
        g_worldSize = {w, h};
        logLine("zoom %.2f: world %dx%d, loaded %dx%d at %d,%d", g_zoom, w, h, loadedWidth, loadedHeight, left, top);
    }
    const int x = cameraX() + (width - w) / 2, y = cameraY() + (height - h) / 2;
    g_worldOffset = {std::clamp(x, left, left + loadedWidth - w) - cameraX(),
                     std::clamp(y, top, top + loadedHeight - h) - cameraY()};
    return true;
}

void __cdecl drawWorld() {
    updateCheats();
    g_worldDrawn = true;
    const auto original = reinterpret_cast<void(__cdecl *)()>(kDrawWorld);
    const int width = at<int>(kScreenWidth), height = at<int>(kScreenHeight);
    const SIZE view = viewSize();
    // The HD textures belong to the world only, so they need it apart from the interface as well.
    if ((g_zoom == 1.0 && !hdEnabled()) || width != view.cx || height != view.cy || !g_copies[kWorld].module ||
        !resizeCopy(kWhite, width, height) || !prepareWorld(width, height)) {
        hideOriginalRain(false);    // nobody else draws it now
        original();
        return;
    }
    const SurfaceView black = surfaceOf(kMain), white = surfaceOf(kWhite);
    memset(black.pixels, 0, size_t(black.width) * black.height * 2);
    memset(white.pixels, 0xff, size_t(white.width) * white.height * 2);
    shareExplored();
    g_split = g_worldMissing = true;
    moveMouseArea(width, height);
    enterWorld();
    original();
    leaveWorld();
}

} // namespace

SurfaceView surfaceOf(int instance) { return g_surfaces[instance]; }
void setSurfaceOf(int instance, SurfaceView surface) { g_surfaces[instance] = surface; }

bool startLayers(HMODULE original, LoadInstance load) {
    if (g_copies[kMain].module) return g_supported;
    g_load = load;
    g_copies[kMain].module = original;
    g_copies[kMain].getInfo = reinterpret_cast<GetInfoFn>(GetProcAddress(original, "DllSlashedGetInfo"));
    g_playerZoom = std::clamp(g_settings.zoom, 0.5, 2.0);
    g_zoom = g_playerZoom * viewFactor();

    bool known = true;
    for (const Redirect &r : kRedirects) known = known && callMatches(r.site, r.target);
    known = known && at<uint32_t>(kPlateSlot) == kDrawPlate;
    const auto *nt = reinterpret_cast<IMAGE_NT_HEADERS *>(reinterpret_cast<uint8_t *>(original) +
                                                          reinterpret_cast<IMAGE_DOS_HEADER *>(original)->e_lfanew);
    known = known && nt->OptionalHeader.SizeOfImage == 0x5b000;
    if (!known) {
        logLine("unknown game version, no zoom");
        return false;
    }
    if (!buildVtable() || !addCopy(kWhite) || !addCopy(kWorld)) {
        logLine("no zoom");
        g_copies[kWorld] = {};
        return false;
    }
    selectGlow(kMain);
    for (const Copy &copy : g_copies) correctDuskLight(copy.module);
    for (const Redirect &r : kRedirects) redirectCall(r.site, r.target, reinterpret_cast<void *>(r.replacement));
    replaceSlot(kPlateSlot, reinterpret_cast<void *>(&drawPlate));
    g_supported = true;
    startCheats();
    startSkills();
    startFlames();
    startGameWindows();
    startWeather();
    startDusk();
    startMotion();
    startAutosave();
    startWindowParts();
    startMapZoom();
    startMainMenu();
    startTradeWindow();
    startVideos();
    logLine("zoom available, now %.2f", g_playerZoom);
    return true;
}

void *wrapContainer(void *container) {
    if (g_supported && container) *static_cast<uint32_t *>(container) = reinterpret_cast<uint32_t>(g_vtable + 1);
    return container;
}

void beginLayers(int argument) {
    if (!g_supported) return;
    dropInterface();
    forgetWindowParts();
    for (Instance i : {kWhite, kWorld})
        if (!g_copies[i].module) continue;
        else if (const auto f = reinterpret_cast<StartFrameFn>(GetProcAddress(g_copies[i].module, "DllSlashedStartFrame")))
            f(argument);
}

void finishLayers() {
    tidyHdWorld();
    setFullPage(g_supported && !g_worldDrawn, g_wideMenu || g_wideJournal);
    tidyMenu(g_wideMenu);
    tidyJournal(g_wideJournal);
    tidyTradeWindow();
    g_worldDrawn = g_wideMenu = g_wideJournal = false;
    if (g_split) {
        const SurfaceView world = surfaceOf(kWorld), white = surfaceOf(kWhite);
        setWorldLayer({world.pixels, white.pixels, world.width, world.height, g_worldOffset.x, g_worldOffset.y, g_zoom});
    } else {
        setWorldLayer({});
        dropScene();
        g_worldMissing = false;
    }
    g_split = false;
}

bool shownWorldPlace(POINT position, POINT *place) {
    if (!g_supported || !at<uint32_t>(kGame) || !at<uint32_t>(kWorldCells)) return false;
    const int width = at<int>(kScreenWidth), height = at<int>(kScreenHeight);
    if (position.x < 0 || position.y < 0 || position.x >= width || position.y >= height) return false;
    *place = {shownPlace(position.x, width) + cameraX(), shownPlace(position.y, height) + cameraY()};
    return true;
}

double currentZoom() { return g_playerZoom; }
bool zoomAvailable() { return g_supported && g_copies[kWorld].module; }

void setZoom(double zoom) {
    zoom = std::clamp(std::round(zoom * 20) / 20, 0.5, 2.0);
    if (zoom == g_playerZoom || !g_supported || !g_copies[kWorld].module) return;
    g_playerZoom = zoom;
    g_zoom = zoom * viewFactor();
    char text[16];
    snprintf(text, sizeof text, "%d", static_cast<int>(std::lround(zoom * 100)));
    WritePrivateProfileStringA("display", "zoom_percent", text, besideDll("dd_renderer.ini").c_str());
}

void changeZoom(int steps) { setZoom(g_playerZoom + steps * 0.1); }
