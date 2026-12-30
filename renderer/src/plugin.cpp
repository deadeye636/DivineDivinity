// Renderer plugin for Divine Divinity 1.0.0.62, installed as slash4.dll.
//
// The original software renderer (slash_original.dll) still draws the picture. It gets our DirectDraw, so the picture
// can have any size and ends up in memory, from where Direct3D 11 shows it on the whole monitor.

#include "cheats.h"
#include "ddraw_shim.h"
#include "game_windows.h"
#include "hd_world.h"
#include "layers.h"
#include "panel.h"
#include "presenter.h"
#include "settings.h"
#include "window_frame.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <intrin.h>
#include <string>
#include <utility>

namespace {

constexpr UINT kTestCursor = WM_APP + 0x3d1;    // lParam: cursor position in output pixels, wParam 0 releases it
constexpr UINT kTestCapture = WM_APP + 0x3d2, kTestPanel = WM_APP + 0x3d3;
constexpr uintptr_t kAfterLastShutdown = 0x40e3b2;  // where WinMain goes on after closing the renderer

HMODULE g_original;
HWND g_window;
bool g_ending = false;
WNDPROC g_gameProcedure;
bool g_testCursorSet = false;
POINT g_testCursor;

// Redirects an import of a loaded module. Returns the previous target or null.
void *patchImport(HMODULE module, const char *library, const char *function, void *target) {
    auto *base = reinterpret_cast<uint8_t *>(module);
    auto *nt = reinterpret_cast<IMAGE_NT_HEADERS *>(base + reinterpret_cast<IMAGE_DOS_HEADER *>(base)->e_lfanew);
    const DWORD imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!imports) return nullptr;
    for (auto *d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(base + imports); d->Name; ++d) {
        if (_stricmp(reinterpret_cast<char *>(base + d->Name), library) != 0 || !d->OriginalFirstThunk) continue;
        auto *names = reinterpret_cast<IMAGE_THUNK_DATA *>(base + d->OriginalFirstThunk);
        auto *slots = reinterpret_cast<IMAGE_THUNK_DATA *>(base + d->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            auto *name = reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(base + names->u1.AddressOfData);
            if (strcmp(name->Name, function) != 0) continue;
            DWORD old;
            if (!VirtualProtect(&slots->u1.Function, 4, PAGE_READWRITE, &old)) return nullptr;
            void *previous = reinterpret_cast<void *>(slots->u1.Function);
            slots->u1.Function = reinterpret_cast<DWORD>(target);
            VirtualProtect(&slots->u1.Function, 4, old, &old);
            return previous;
        }
    }
    return nullptr;
}

// The game reads the mouse with GetCursorPos and ScreenToClient only.
BOOL WINAPI onScreenToClient(HWND window, POINT *p) {
    if (window == g_window && g_testCursorSet) {
        *p = outputToPicture(g_testCursor);
        return TRUE;
    }
    if (!ScreenToClient(window, p)) return FALSE;
    if (window == g_window) *p = outputToPicture(*p);
    return TRUE;
}

// In a test only the script operates the game: its messages are posted and have no device. The frame of the window still obeys the real mouse.
bool isRealInput(UINT message) {
    if (!(message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) && !(message >= WM_KEYFIRST && message <= WM_KEYLAST)) return false;
    INPUT_MESSAGE_SOURCE source{};
    return GetCurrentInputMessageSource(&source) && source.deviceType != IMDT_UNAVAILABLE;
}

// Ctrl+T, a cheat. True if neither the game nor our windows must see the message, so also for the character and the release.
bool teleportMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    static bool held = false;
    // Without Ctrl, let go before T, the repetitions become letters.
    if (message == WM_CHAR) return held && (wParam == 'T' - 'A' + 1 || wParam == 't' || wParam == 'T');
    if (wParam != 'T' || (message != WM_KEYDOWN && message != WM_KEYUP)) return false;
    if (message == WM_KEYUP) return std::exchange(held, false);
    if (lParam & (1 << 30)) return held;    // a repetition
    held = GetKeyState(VK_CONTROL) < 0 && cheatsAvailable();
    if (!held) return false;
    POINT p;
    mousePosition(&p);
    if (!underPanel(p)) {
        teleportTo(p);
        finishRequests();
    }
    return true;
}

LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (g_settings.testInput && isRealInput(message)) return 0;
    LRESULT result;
    if (frameMessage(window, message, wParam, lParam, &result)) return result;
    if (message == kTestCursor && g_settings.testInput) {
        g_testCursorSet = wParam != 0;
        g_testCursor = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
        return 0;
    }
    if (message == kTestCapture && g_settings.testInput) {
        requestCapture();
        return 0;
    }
    if (message == WM_MOUSEWHEEL && (LOWORD(wParam) & MK_CONTROL)) {
        changeZoom(static_cast<short>(HIWORD(wParam)) > 0 ? 1 : -1);
        showZoom();
        return 0;
    }
    if (message == kTestPanel && g_settings.testInput) {
        if (wParam) toggleCheatPanel();
        else togglePanel();
        return 0;
    }
    if (teleportMessage(message, wParam, lParam)) return 0;
    if (panelMessage(message, wParam, lParam)) {
        finishRequests();
        return 0;
    }
    if (gameWindowMessage(message, wParam, lParam)) return 0;
    if (message == WM_ACTIVATE) logLine(LOWORD(wParam) == WA_INACTIVE ? "window inactive" : "window active");
    // The game stops when it loses the focus; a test runs in the background.
    if (g_settings.testInput && ((message == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE) ||
                                 (message == WM_ACTIVATEAPP && !wParam) || message == WM_KILLFOCUS))
        return 0;
    // The upper half says whether the window is minimized. The game takes any number but 0 for active and would go on unseen.
    if (message == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE) wParam = 0;
    if (message >= WM_MOUSEFIRST && message <= WM_MBUTTONDBLCLK) {
        POINT p{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
        p = outputToPicture(p);
        lParam = MAKELPARAM(p.x, p.y);
    }
    return CallWindowProcA(g_gameProcedure, window, message, wParam, lParam);
}

// Further copies of the renderer draw for the same window.
HWND WINAPI onCreateWindowAgain(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, void *) {
    return g_window;
}

HWND WINAPI onCreateWindow(DWORD, LPCSTR className, LPCSTR title, DWORD, int, int, int, int, HWND parent, HMENU menu,
                           HINSTANCE instance, void *parameter) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const SIZE size = outputSize();
    g_window = CreateWindowExA(0, className, title, WS_POPUP, 0, 0, size.cx, size.cy, parent, menu, instance, parameter);
    if (g_window) {
        g_gameProcedure = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrA(g_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&windowProcedure)));
        frameWindow(g_window);
    }
    logLine("window %p, %ldx%ld", g_window, size.cx, size.cy);
    return g_window;
}

BOOL WINAPI onMoveWindow(HWND window, int, int, int, int, BOOL repaint) { return keepWindowSize(window, repaint != 0); }

// Test runs only: notes where the game crashed.
LONG CALLBACK onException(EXCEPTION_POINTERS *e) {
    const DWORD code = e->ExceptionRecord->ExceptionCode;
    static int count = 0;
    if ((code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_INT_DIVIDE_BY_ZERO &&
         code != EXCEPTION_PRIV_INSTRUCTION && code != EXCEPTION_STACK_OVERFLOW) || ++count > 5)
        return EXCEPTION_CONTINUE_SEARCH;
    const CONTEXT &c = *e->ContextRecord;
    HMODULE module = nullptr;
    char name[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(c.Eip), &module))
        GetModuleFileNameA(module, name, MAX_PATH);
    const char *file = strrchr(name, '\\');
    logLine("exception %08lx at %s+%lx, address %lx, eax %lx ebx %lx ecx %lx edx %lx esi %lx edi %lx", code,
            file ? file + 1 : name, c.Eip - reinterpret_cast<DWORD>(module), e->ExceptionRecord->ExceptionInformation[1],
            c.Eax, c.Ebx, c.Ecx, c.Edx, c.Esi, c.Edi);
    if (code != EXCEPTION_STACK_OVERFLOW) {
        std::string stack;
        char text[16];
        const auto *p = reinterpret_cast<uint32_t *>(c.Esp);
        for (int i = 0; i < 24 && !IsBadReadPtr(p + i, 4); ++i) {
            wsprintfA(text, " %x", p[i]);
            stack += text;
        }
        logLine("stack%s, renderer at %p, original at %p", stack.c_str(), g_self, g_original);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

// Test runs only: notes where the game is when no picture arrives for three seconds.
DWORD WINAPI watchdog(void *gameThread) {
    int last = -1, still = 0;
    for (;;) {
        Sleep(1000);
        const int now = presentedFrames();
        still = now == last ? still + 1 : 0;
        last = now;
        if (!still || still % 3) continue;
        CONTEXT c{};
        c.ContextFlags = CONTEXT_CONTROL;
        uint32_t found[24];
        int count = 0;
        SuspendThread(gameThread);
        if (GetThreadContext(gameThread, &c)) {
            MEMORY_BASIC_INFORMATION area{};
            VirtualQuery(reinterpret_cast<void *>(c.Esp), &area, sizeof area);
            const auto end = reinterpret_cast<uint32_t>(area.BaseAddress) + static_cast<uint32_t>(area.RegionSize);
            for (uint32_t p = c.Esp; p + 4 <= end && count < 24; p += 4) {
                const uint32_t value = *reinterpret_cast<uint32_t *>(p);
                if (value > 0x401000 && value < 0x606000 && reinterpret_cast<uint8_t *>(value)[-5] == 0xE8) found[count++] = value;
            }
        }
        ResumeThread(gameThread); // before anything that takes a lock the game could hold
        std::string stack;
        char text[16];
        for (int i = 0; i < count; ++i) {
            wsprintfA(text, " %x", found[i]);
            stack += text;
        }
        logLine("no picture since frame %d for %d s, at %08lx, stack%s", now, still, c.Eip, stack.c_str());
    }
}

bool patch(HMODULE module, const char *library, const char *function, void *target) {
    if (patchImport(module, library, function, target)) return true;
    logLine("import %s not found", function);
    return false;
}

bool patchRenderer(HMODULE module, int instance) {
    bool complete = patch(module, "DDRAW.dll", "DirectDrawCreate", reinterpret_cast<void *>(shimDirectDrawCreate(instance)));
    complete &= patch(module, "DDRAW.dll", "DirectDrawEnumerateA", reinterpret_cast<void *>(&shimDirectDrawEnumerateA));
    complete &= patch(module, "USER32.dll", "CreateWindowExA",
                      instance == kMain ? reinterpret_cast<void *>(&onCreateWindow) : reinterpret_cast<void *>(&onCreateWindowAgain));
    complete &= patch(module, "USER32.dll", "MoveWindow", reinterpret_cast<void *>(&onMoveWindow));
    return complete;
}

// Windows loads a DLL a second time only from another file.
HMODULE loadCopy(Instance instance) {
    const std::string file = besideDll(instance == kWhite ? "slash_copy_white.dll" : "slash_copy_world.dll");
    CopyFileA(besideDll("slash_original.dll").c_str(), file.c_str(), FALSE);
    HMODULE module = LoadLibraryA(file.c_str());
    return module && patchRenderer(module, instance) ? module : nullptr;
}

bool loadOriginal() {
    if (g_original) return true;
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); // before the monitor is measured
    loadSettings();
    prepareOriginalSettings();
    g_original = LoadLibraryA(besideDll("slash_original.dll").c_str());
    if (!g_original) {
        logLine("slash_original.dll not found");
        return false;
    }
    return patchRenderer(g_original, kMain) &&
           patch(GetModuleHandleA(nullptr), "USER32.dll", "ScreenToClient", reinterpret_cast<void *>(&onScreenToClient));
}

template <class Function> Function original(const char *name) {
    return loadOriginal() ? reinterpret_cast<Function>(GetProcAddress(g_original, name)) : nullptr;
}

} // namespace

void mousePosition(POINT *p) {
    if (GetCursorPos(p)) onScreenToClient(g_window, p);
}

// Test runs only: takes the free addresses below 2 GB, so that new areas lie above. Small
// allocations may still come from heaps that were reserved before.
static void blockLowAddresses() {
    static bool done = false;
    if (done) return;
    done = true;
    MEMORY_BASIC_INFORMATION area{};
    uint64_t blocked = 0;
    for (uint32_t p = 0x10000; p < 0x7fff0000 && VirtualQuery(reinterpret_cast<void *>(p), &area, sizeof area);) {
        const uint32_t base = reinterpret_cast<uint32_t>(area.BaseAddress);
        const uint32_t start = (base + 0xffff) & ~0xffffu, end = std::min<uint32_t>(base + area.RegionSize, 0x7fff0000);
        if (area.State == MEM_FREE && end > start && VirtualAlloc(reinterpret_cast<void *>(start), end - start, MEM_RESERVE, PAGE_NOACCESS))
            blocked += end - start;
        p = base + area.RegionSize;
    }
    MEMORYSTATUSEX memory{sizeof memory};
    GlobalMemoryStatusEx(&memory);
    logLine("%llu MB below 2 GB blocked, %llu of %llu MB of addresses free", blocked >> 20, memory.ullAvailVirtual >> 20,
            memory.ullTotalVirtual >> 20);
}

extern "C" int __cdecl DllSlashedInit(void *instance, void *procedure, int windowed) {
    static const auto f = original<int(__cdecl *)(void *, void *, int)>("DllSlashedInit");
    if (g_settings.testInput) AddVectoredExceptionHandler(1, &onException);
    if (g_settings.highMemory) blockLowAddresses();
    const int result = f ? f(instance, procedure, windowed) : 0;
    logLine("init(windowed %d) = %d", windowed, result);
    const char *const glow[] = {"DllSlashedGlowDrawLine", "DllSlashedGlowDrawRect", "DllSlashedGlowDrawSquare",
                                "DllSlashedGlowDrawQuad"};
    for (int i = 0; i < 4 && g_original; ++i) glowTargets[i] = GetProcAddress(g_original, glow[i]);
    if (result) startLayers(g_original, &loadCopy);
    static bool watching = false;
    if (g_settings.testInput && !watching) {
        watching = true;
        HANDLE thread = nullptr;
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &thread, 0, FALSE, DUPLICATE_SAME_ACCESS);
        CloseHandle(CreateThread(nullptr, 0, &watchdog, thread, 0, nullptr));
    }
    return result;
}

extern "C" void __cdecl DllSlashedShutdown() {
    static const auto f = original<void(__cdecl *)()>("DllSlashedShutdown");
    // Freeing thousands of textures one by one took over a minute at times. At the end of the game Windows frees everything at
    // once. The other caller loads the renderer again and needs the memory back.
    g_ending = _ReturnAddress() == reinterpret_cast<void *>(kAfterLastShutdown);
    if (f) f();
    if (g_ending) keepInterfaceSize();
    else stopPresenter();
    logLine("shut down%s", g_ending ? ", the game ends" : "");
}

extern "C" void *__cdecl DllSlashedGetInfo(int type) {
    static const auto f = original<void *(__cdecl *)(int)>("DllSlashedGetInfo");
    void *object = f ? f(type) : nullptr;
    return type == 0 ? wrapContainer(object) : object;
}

extern "C" int __cdecl DllSlashedStartFrame(int argument) {
    static const auto f = original<int(__cdecl *)(int)>("DllSlashedStartFrame");
    beginLayers(argument);
    return f ? f(argument) : 0;
}

extern "C" int __cdecl DllSlashedEndFrame() {
    static const auto f = original<int(__cdecl *)()>("DllSlashedEndFrame");
    finishLayers();
    return f ? f() : 0;
}

// Glowing shapes belong to the world or the interface, depending on who draws them.
// Lines of a spell are drawn by our own renderer if it can, see takeGlowLine.
extern "C" __declspec(naked) void DllSlashedGlowDrawLine() {
    __asm {
        lea eax, [esp + 4]
        push eax
        call takeGlowLine
        add esp, 4
        test al, al
        jz untaken
        ret
    untaken:
        jmp dword ptr [glowTargets]
    }
}
extern "C" __declspec(naked) void DllSlashedGlowDrawRect() { __asm jmp dword ptr [glowTargets + 4] }
extern "C" __declspec(naked) void DllSlashedGlowDrawSquare() { __asm jmp dword ptr [glowTargets + 8] }
extern "C" __declspec(naked) void DllSlashedGlowDrawQuad() { __asm jmp dword ptr [glowTargets + 12] }

// The remaining exports go straight to the original.
#define FORWARD(name) __pragma(comment(linker, "/EXPORT:" name "=slash_original." name))
FORWARD("DllSlashedInternalApplyConfiguration")
FORWARD("DllSlashedGetIdentification")
FORWARD("DllSlashedGetDate")
FORWARD("DllSlashedGetMajorVersion")
FORWARD("DllSlashedGetMinorVersion")
FORWARD("DllSlashedGetResolutions")

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID ending) {
    // The game has written its files by now. Going on would destroy our global objects and free the textures after all.
    if (reason == DLL_PROCESS_DETACH && ending && g_ending) TerminateProcess(GetCurrentProcess(), 0);
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = instance;
        DisableThreadLibraryCalls(instance);
        HMODULE pinned; // the patched imports have to stay valid
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                           reinterpret_cast<LPCSTR>(&patchImport), &pinned);
    }
    return TRUE;
}
