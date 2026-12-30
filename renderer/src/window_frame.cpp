#include "window_frame.h"
#include "panel_window.h"
#include "settings.h"

#include <algorithm>
#include <string>

namespace {

constexpr DWORD kFrame = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;

bool g_framed = false;
POINT g_place{};            // as in the settings, or the usual one
int g_shownBy = 0;          // calls of ShowCursor that made the pointer visible
bool g_asking = false;

SIZE wholeSize(UINT dpi) {
    const SIZE out = outputSize();
    RECT r{0, 0, out.cx, out.cy};
    AdjustWindowRectExForDpi(&r, kFrame, FALSE, 0, dpi);
    return {r.right - r.left, r.bottom - r.top};
}

MONITORINFO monitorAt(POINT p, DWORD otherwise) {
    MONITORINFO info{sizeof info};
    const HMONITOR monitor = MonitorFromPoint(p, otherwise);
    if (!monitor || !GetMonitorInfoA(monitor, &info)) return {};
    return info;
}

POINT titleOf(POINT place, LONG width) { return {place.x + width / 2, place.y + 10}; }

// The place of the last time, if its title bar can still be reached.
bool lastPlace(LONG width, POINT *to) {
    const std::string file = besideDll("dd_renderer.ini");
    char x[16], y[16];
    if (!GetPrivateProfileStringA("display", "window_x", "", x, sizeof x, file.c_str()) ||
        !GetPrivateProfileStringA("display", "window_y", "", y, sizeof y, file.c_str())) return false;
    const POINT place{atoi(x), atoi(y)}, title = titleOf(place, width);
    const MONITORINFO monitor = monitorAt(title, MONITOR_DEFAULTTONULL);
    if (!monitor.cbSize || !PtInRect(&monitor.rcWork, title)) return false;
    *to = place;
    return true;
}

void keepPlace(HWND window) {
    RECT r;
    if (IsIconic(window) || !GetWindowRect(window, &r) || (r.left == g_place.x && r.top == g_place.y)) return;
    g_place = {r.left, r.top};
    saveSetting("window_x", r.left);
    saveSetting("window_y", r.top);
}

// The game hides the pointer of Windows, because it draws its own. On the frame and while another window is in front that one stands still.
void showPointer(bool shown) {
    if (shown && !g_shownBy) {
        int count;
        do {
            count = ShowCursor(TRUE);
            ++g_shownBy;
        } while (count < 0);
    } else if (!shown) {
        for (; g_shownBy; --g_shownBy) ShowCursor(FALSE);
    }
}

// Closing the window ends the game at once, without saving.
bool mayClose(HWND window) {
    if (g_asking) return false;
    g_asking = true;
    showPointer(true);
    const int answer = MessageBoxW(window, tr(L"Quit the game? What has not been saved is lost.", L"Spiel beenden? Was nicht gespeichert ist, geht verloren."), L"Divine Divinity",
                                   MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION);
    g_asking = false;
    return answer == IDYES;
}

} // namespace

void frameWindow(HWND window) {
    if (g_settings.windowWidth <= 0 || g_settings.windowHeight <= 0) return;
    // First where it was, then on the main monitor. Each may have another scale, which the window knows only once it is there.
    POINT place{};
    for (bool kept = lastPlace(g_settings.windowWidth, &place);; kept = false, place = {}) {
        SetWindowPos(window, nullptr, place.x, place.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        const MONITORINFO monitor = monitorAt(kept ? titleOf(place, g_settings.windowWidth) : place, MONITOR_DEFAULTTOPRIMARY);
        const RECT &all = monitor.rcMonitor, &free = monitor.rcWork;
        const SIZE whole = wholeSize(GetDpiForWindow(window));
        if (whole.cx > all.right - all.left || whole.cy > all.bottom - all.top) {
            if (kept) continue;
            return;
        }
        if (!kept) place = {std::max(free.left, (free.left + free.right - whole.cx) / 2), std::max(free.top, (free.top + free.bottom - whole.cy) / 2)};
        g_framed = true;
        g_place = place;
        // The original forbids closing for all windows of its class, and the menu of the title bar has been made accordingly.
        SetClassLongPtrA(window, GCL_STYLE, GetClassLongPtrA(window, GCL_STYLE) & ~CS_NOCLOSE);
        GetSystemMenu(window, TRUE);
        SetWindowLongPtrA(window, GWL_STYLE, kFrame | (GetWindowLongPtrA(window, GWL_STYLE) & WS_VISIBLE));
        SetWindowPos(window, nullptr, place.x, place.y, whole.cx, whole.cy, SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
}

bool keepWindowSize(HWND window, bool repaint) {
    const SIZE size = outputSize();
    if (!g_framed) return MoveWindow(window, 0, 0, size.cx, size.cy, repaint) != 0;
    const SIZE whole = wholeSize(GetDpiForWindow(window));
    return SetWindowPos(window, nullptr, 0, 0, whole.cx, whole.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | (repaint ? 0 : SWP_NOREDRAW)) != 0;
}

bool frameMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam, LRESULT *result) {
    if (!g_framed) return false;
    *result = 0;
    switch (message) {
    case WM_SETCURSOR:
        showPointer(LOWORD(lParam) != HTCLIENT || GetForegroundWindow() != window);
        if (LOWORD(lParam) == HTCLIENT && g_shownBy) {
            SetCursor(LoadCursorA(nullptr, IDC_ARROW));
            *result = TRUE;
            return true;
        }
        return false;
    case WM_SYSCOMMAND:
        // The game shows the names of things with Alt, which would open the menu of the title bar.
        if ((wParam & 0xfff0) == SC_KEYMENU) return true;
        return (wParam & 0xfff0) == SC_CLOSE && !mayClose(window);
    case WM_EXITSIZEMOVE:
    case WM_DESTROY:    // keys of Windows can move it, too
        keepPlace(window);
        return false;
    case WM_GETDPISCALEDSIZE:   // on a monitor with another scale the frame changes, the picture does not
        *reinterpret_cast<SIZE *>(lParam) = wholeSize(static_cast<UINT>(wParam));
        *result = TRUE;
        return true;
    case WM_DPICHANGED: {
        const RECT &r = *reinterpret_cast<const RECT *>(lParam);
        const SIZE whole = wholeSize(LOWORD(wParam));   // a minimized window is not asked for its size before
        SetWindowPos(window, nullptr, r.left, r.top, whole.cx, whole.cy, SWP_NOZORDER | SWP_NOACTIVATE);
        return true;
    }
    // A button that goes down in the picture and up outside would stay pressed for the game. In a test the real mouse is not ours.
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN:
        if (!g_settings.testInput) SetCapture(window);
        return false;
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP:
        if (!(wParam & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON)) && GetCapture() == window) ReleaseCapture();
        return false;
    }
    return false;
}
