#include "panel_window.h"

#include <algorithm>
#include <cmath>
#include <utility>

double PanelWindow::unit() const {
    const double usual = std::max(1.0, m_output.cy / 900.0 * kUsualHeight / g_settings.viewHeight);
    return sign() ? usual : std::min(usual, double(m_output.cy) / wholeHeight());   // a small window still shows all of it
}
int PanelWindow::scaled(int value) const { return static_cast<int>(std::lround(value * unit())); }
RECT PanelWindow::scaled(const RECT &r) const {
    RECT pixels{scaled(r.left), scaled(r.top), scaled(r.right), scaled(r.bottom)};
    if (framed()) OffsetRect(&pixels, scaled(kSide), scaled(kTop));
    return pixels;
}

RECT PanelWindow::closeButton() const {
    if (!m_skinned) return {m_width - 34, 10, m_width - 10, 34};
    // 60 x 33 pixels of the game, 46 above the lower edge; a unit is 768 / 900 of them.
    const int bottom = m_height + kBottom;
    return {m_width / 2 - 35, bottom - 53, m_width / 2 + 35, bottom - 15};
}

RECT PanelWindow::place() const {
    const int width = scaled(wholeWidth()), height = scaled(wholeHeight());
    const int across = std::max<int>(0, m_output.cx - width), down = std::max<int>(0, m_output.cy - height);
    POINT at{m_side == kMiddle ? across / 2 : m_side == kLeftCorner ? std::min(across, scaled(24)) : std::max(0, across - scaled(24)),
             std::min(down, scaled(sign() ? 24 : 40))};
    if (m_moving) at = m_at;
    else if (m_kept.place && m_kept.place->x >= 0 && m_kept.place->y >= 0) at = {MulDiv(across, m_kept.place->x, 10000), MulDiv(down, m_kept.place->y, 10000)};
    return {at.x, at.y, at.x + width, at.y + height};
}

// Moves the window with the mouse. It stays on the output as a whole.
void PanelWindow::moveTo(POINT mouse) {
    m_at = {std::clamp<LONG>(mouse.x - m_hold.x, 0, std::max<LONG>(0, m_output.cx - scaled(wholeWidth()))),
            std::clamp<LONG>(mouse.y - m_hold.y, 0, std::max<LONG>(0, m_output.cy - scaled(wholeHeight())))};
}

void PanelWindow::endMove() {
    if (!m_moving) return;
    const RECT now = place();
    m_moving = false;
    const RECT before = place();
    if (now.left == before.left && now.top == before.top) return;   // only a click
    const LONG across = m_output.cx - scaled(wholeWidth()), down = m_output.cy - scaled(wholeHeight());
    *m_kept.place = {across > 0 ? MulDiv(m_at.x, 10000, across) : 0, down > 0 ? MulDiv(m_at.y, 10000, down) : 0};
    saveSetting(m_kept.x, m_kept.place->x);
    saveSetting(m_kept.y, m_kept.place->y);
}

void PanelWindow::fill(const RECT &pixels, COLORREF color) {
    SetDCBrushColor(m_dc, color);
    FillRect(m_dc, &pixels, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void PanelWindow::drawSkinBox(const RECT &pixels, SkinPart part) {
    const int height = pixels.bottom - pixels.top;
    const double rows = part == kSkinGroove ? 22 : 48;  // height of the image
    GdiFlush();
    if (const SkinImage *image = skinImage(part, height / rows)) drawSkinWide(canvas(), *image, pixels.left, pixels.top, pixels.right - pixels.left);
}

void PanelWindow::box(const RECT &pixels, COLORREF inner) {
    if (m_skinned && inner != kBack) {
        drawSkinBox(pixels, inner == kGroove || inner == kButtonLit || inner == kRow ? kSkinGroove : inner == kButtonHot ? kSkinButtonHot : kSkinButton);
        return;
    }
    fill(pixels, kFrame);
    RECT inside = pixels;
    const int border = std::max(1, scaled(1));
    InflateRect(&inside, -border, -border);
    fill(inside, inner);
}

void PanelWindow::text(const wchar_t *what, const RECT &units, int size, UINT align) {
    RECT r = scaled(units);
    if (m_skinned) {
        GdiFlush();
        const SkinFont font = GetTextColor(m_dc) == kFrame || size < 12 ? kFontQuiet : size >= 18 ? kFontTitle : kFontText;
        drawSkinText(canvas(), font, what, r, 0.8 * size * unit(), align);
        return;
    }
    HFONT font = CreateFontW(-scaled(size), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Palatino Linotype");
    const HGDIOBJ before = SelectObject(m_dc, font);
    DrawTextW(m_dc, what, -1, &r, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(m_dc, before);
    DeleteObject(font);
}

void PanelWindow::button(const RECT &units, const wchar_t *label, bool lit) {
    box(scaled(units), over(units) ? kButtonHot : lit ? kButtonLit : kButton);
    if (m_skinned) {
        GdiFlush();
        drawSkinText(canvas(), lit && !over(units) ? kFontTitle : kFontButton, label, scaled(units), 0.8 * 15 * unit(), DT_CENTER);
        return;
    }
    text(label, units, 15, DT_CENTER);
}

// The cursor of the game lies in its picture, below the window.
void PanelWindow::drawCursor() {
    if (m_skinned) {
        GdiFlush();
        if (const SkinImage *image = skinImage(kSkinCursor, skinScale())) drawSkin(canvas(), *image, {0, 0, image->width, image->height}, m_mouse.x, m_mouse.y);
        return;
    }
    static constexpr POINT kArrow[] = {{0, 0}, {0, 17}, {4, 13}, {7, 19}, {10, 18}, {7, 12}, {12, 12}};
    POINT points[7];
    for (int i = 0; i < 7; ++i) points[i] = {m_mouse.x + scaled(kArrow[i].x), m_mouse.y + scaled(kArrow[i].y)};
    SetDCBrushColor(m_dc, RGB(240, 236, 220));
    SetDCPenColor(m_dc, RGB(0, 0, 0));
    SelectObject(m_dc, GetStockObject(DC_BRUSH));
    SelectObject(m_dc, GetStockObject(DC_PEN));
    Polygon(m_dc, points, 7);
}

bool PanelWindow::createImage() {
    if (!m_dc) {
        m_dc = CreateCompatibleDC(nullptr);
        m_noBitmap = GetCurrentObject(m_dc, OBJ_BITMAP);
    }
    SelectObject(m_dc, m_noBitmap); // a selected bitmap must not be deleted
    if (m_bitmap) DeleteObject(m_bitmap);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof info.bmiHeader, scaled(wholeWidth()), -scaled(wholeHeight()), 1, 32, BI_RGB};
    void *bits = nullptr;
    m_bitmap = CreateDIBSection(m_dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    m_pixels = static_cast<uint32_t *>(bits);
    m_empty.clear();
    if (!m_bitmap) return false;
    SelectObject(m_dc, m_bitmap);
    SetBkMode(m_dc, TRANSPARENT);
    SetTextColor(m_dc, kText);
    return true;
}

void PanelWindow::toggle() {
    if (!m_open && !allowed()) return;
    endMove();
    m_open = !m_open;
    release();
    m_dirty = true;
}

// Whoever got a button or key going down also gets its release, otherwise the game would keep it pressed or see a click that
// never began.
bool PanelWindow::keyMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    if (message != WM_CHAR) m_dropCharacter = false;
    else if (m_dropCharacter || (m_open && typing())) return true;
    if (message == WM_CHAR) return m_ownKey && (wParam == WPARAM(m_key - 'A' + 1) || wParam == 0x1B); // with Ctrl, escape
    if (message == WM_KEYDOWN && !(lParam & (1 << 30))) {   // not a repetition
        const bool ours = (wParam == WPARAM(m_key) && GetKeyState(VK_CONTROL) < 0 && allowed()) || (wParam == VK_ESCAPE && m_open);
        if (ours) {
            m_ownKey = wParam;
            toggle();
        } else if (m_ownKey == wParam) {
            m_ownKey = 0;   // its release got lost, for example to another window
        }
        if (ours) return true;
    }
    if (m_ownKey && wParam == m_ownKey) {
        if (message == WM_KEYUP) m_ownKey = 0;
        return true;
    }
    bool &swallowed = m_swallowed[wParam & 0xff];
    if (message == WM_KEYUP) return std::exchange(swallowed, false);
    if (message != WM_KEYDOWN) return false;
    const bool repeated = (lParam & (1 << 30)) != 0;
    if (!m_open || !typing()) {
        if (!repeated) swallowed = false;   // its release got lost
        return swallowed;                   // still held since typing
    }
    if (!repeated) swallowed = true;        // the release of a key the game knows as pressed still goes there
    if (!repeated && takeKey(static_cast<int>(wParam))) {
        m_dropCharacter = true;
        return true;
    }
    // The game does not turn all keys into WM_CHAR, so we do it ourselves.
    BYTE keys[256];
    WORD characters[2]{};
    if (GetKeyboardState(keys) && ToAscii(static_cast<UINT>(wParam), (lParam >> 16) & 0xff, keys, characters, 0) == 1)
        type(static_cast<char>(characters[0]));
    return true;
}

bool PanelWindow::message(UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_KEYDOWN || message == WM_KEYUP || message == WM_CHAR) return keyMessage(message, wParam, lParam);
    if (message == WM_MOUSEWHEEL && m_open && m_output.cx) {
        const RECT area = place();
        if (!inside({0, 0, area.right - area.left, area.bottom - area.top})) return false;
        m_wheel += static_cast<short>(HIWORD(wParam));  // touchpads send less than a whole step
        const int steps = m_wheel / WHEEL_DELTA;
        m_wheel -= steps * WHEEL_DELTA;
        return wheel(steps);
    }
    if (message < WM_MOUSEFIRST || message > WM_MBUTTONDBLCLK || !m_output.cx) return false;
    if (m_moving) {
        if (message == WM_MOUSEMOVE && (wParam & MK_LBUTTON)) moveTo({static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))});
        else if (message == WM_MOUSEMOVE || message == WM_LBUTTONUP) endMove();
    }
    const RECT area = place();
    const RECT whole{0, 0, area.right - area.left, area.bottom - area.top};
    const bool wasInside = inside(whole);
    m_mouse = {static_cast<short>(LOWORD(lParam)) - area.left, static_cast<short>(HIWORD(lParam)) - area.top};
    const bool isInside = m_open && inside(whole);
    m_dirty |= m_open && (isInside || wasInside);

    int button = 0;
    bool down = false;
    switch (message) {
    case WM_MOUSEMOVE:
        if (wParam & MK_LBUTTON) drag();
        else release();
        return false; // the game keeps following the mouse
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: down = true; [[fallthrough]];
    case WM_LBUTTONUP: button = MK_LBUTTON; break;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: down = true; [[fallthrough]];
    case WM_RBUTTONUP: button = MK_RBUTTON; break;
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: down = true; [[fallthrough]];
    case WM_MBUTTONUP: button = MK_MBUTTON; break;
    default: return false;
    }
    if (button == MK_LBUTTON) release();
    if (!down) {
        const bool ours = (m_ownButtons & button) != 0;
        m_ownButtons &= ~button;
        return ours;
    }
    if (!isInside) {
        m_ownButtons &= ~button;
        return false;
    }
    m_ownButtons |= button;
    if (button != MK_LBUTTON) return true;
    const RECT content = scaled(RECT{0, 0, m_width, m_height});
    if (over(closeButton())) {
        toggle();
    } else if (m_kept.place && (!inside(content) || holdable())) {
        m_hold = m_mouse;
        m_at = {area.left, area.top};
        m_moving = true;
        grabbed();
    } else {
        press();
    }
    return true;
}

PanelImage PanelWindow::image(SIZE output) {
    if (!visible()) return {};
    PanelImage image;
    const bool skinned = skinAvailable();
    if (output.cx != m_output.cx || output.cy != m_output.cy || skinned != m_skinned || !m_bitmap) {
        m_output = output;
        m_skinned = skinned;
        if (!createImage()) return {};
        m_dirty = true;
    }
    if (outdated() || m_dirty) {
        const RECT whole{0, 0, scaled(wholeWidth()), scaled(wholeHeight())};
        if (sign()) {
            box(whole, kGroove);
        } else if (m_skinned) {
            GdiFlush();
            const Canvas all = canvas();
            const size_t size = size_t(all.width) * all.height;
            if (m_empty.empty() && drawSkinWindow(all, skinScale())) m_empty.assign(m_pixels, m_pixels + size);
            if (m_empty.size() == size) std::copy(m_empty.begin(), m_empty.end(), m_pixels);
            else fill(whole, kBack);
        } else {
            box(whole, kBack);
        }
        draw();
        if (m_open) {
            const RECT close = closeButton(), at = scaled(close);
            if (!m_skinned) {
                box(at, over(close) ? kButtonHot : kButton);
                text(L"×", close, 18, DT_CENTER);
            } else if (over(close)) {
                GdiFlush();
                if (const SkinImage *hot = skinImage(kSkinCloseHot, skinScale()))
                    drawSkin(canvas(), *hot, {0, 0, hot->width, hot->height}, (at.left + at.right - hot->width) / 2, (at.top + at.bottom - hot->height) / 2);
            }
            if (inside(whole)) drawCursor();
        }
        GdiFlush();
        m_dirty = false;
        image.changed = true;
    }
    image.pixels = m_pixels;
    image.place = place();
    return image;
}
