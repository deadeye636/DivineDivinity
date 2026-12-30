// Base of the small windows the renderer draws over the game: frame, drawing, mouse and keyboard.
#pragma once
#include <windows.h>
#include <cstdint>
#include <vector>
#include "settings.h"
#include "skin.h"

// The windows speak German in the German game and English in every other one.
inline const wchar_t *tr(const wchar_t *english, const wchar_t *german) { return g_settings.german ? german : english; }

struct PanelImage {
    const uint32_t *pixels = nullptr; // null while the window is hidden
    RECT place{};                     // on the output
    bool changed = false;             // since the last call
};

// Layout in units; one unit is a pixel at an output height of 900.
class PanelWindow {
public:
    enum Side { kMiddle, kRight, kCorner, kLeftCorner };    // the corners: a small sign at the top right or left that only shows something
    // Where the player has moved it, and the settings that remember that.
    struct Kept { POINT *place; const char *x, *y; };
    // Ctrl and the key open and close it.
    PanelWindow(int width, int height, char key, Side side, Kept kept = {}) : m_width(width), m_height(height), m_key(key), m_side(side), m_kept(kept) {}
    PanelWindow(const PanelWindow &) = delete;
    PanelWindow &operator=(const PanelWindow &) = delete;

    bool isOpen() const { return m_open; }
    void toggle();
    // Offers a window message, before its mouse position is converted. True if the game must not see it.
    bool message(UINT message, WPARAM wParam, LPARAM lParam);
    PanelImage image(SIZE output);
    RECT covered() const { return m_open && m_output.cx ? place() : RECT{}; }   // on the output

protected:
    ~PanelWindow() = default;
    virtual bool allowed() const { return true; }          // may be opened
    virtual bool visible() { return m_open; }
    virtual void draw() = 0;                               // everything but frame, close button and cursor
    virtual void press() = 0;                              // left button went down inside
    virtual bool holdable() const { return m_mouse.y < scaled(RECT{0, 0, m_width, 44}).bottom; }   // no control here, so the window can be moved
    virtual void grabbed() {}                              // the window is about to be moved
    virtual void drag() {}                                 // mouse moved with the left button held
    virtual void release() {}                              // left button is up
    virtual bool typing() const { return false; }          // the window takes all keys while it is open
    virtual void type(char) {}
    virtual bool takeKey(int) { return false; }            // while typing: a virtual key, before it becomes a character
    virtual bool wheel(int) { return false; }              // steps, positive is up; true if the game must not see them
    virtual bool outdated() { return false; }              // shown values have changed; remembers the new ones

    RECT place() const;                                    // on the output
    double unit() const;
    int scaled(int value) const;
    RECT scaled(const RECT &r) const;
    bool inside(const RECT &pixels) const { return PtInRect(&pixels, m_mouse) != 0; }
    bool over(const RECT &units) const { return inside(scaled(units)); }
    void redraw() { m_dirty = true; }

    void fill(const RECT &pixels, COLORREF color);
    void box(const RECT &pixels, COLORREF inner);
    void text(const wchar_t *what, const RECT &units, int size, UINT align);
    void button(const RECT &units, const wchar_t *label, bool lit = false);

    POINT m_mouse{-1, -1};
    SIZE m_output{};
    HDC m_dc = nullptr;

    static constexpr COLORREF kBack = RGB(16, 38, 40), kFrame = RGB(148, 122, 72), kText = RGB(228, 208, 154),
                              kGroove = RGB(6, 18, 20), kButton = RGB(40, 66, 66), kButtonHot = RGB(64, 96, 94),
                              kButtonLit = RGB(112, 84, 34), kRow = RGB(40, 66, 67);  // of a list; plain like a button, but not in the look of the game

private:
    // With the look of the game the frame lies around the content, and the button to close is part of it.
    static constexpr int kSide = 8, kTop = 16, kBottom = 64;
    int wholeWidth() const { return m_width + (framed() ? 2 * kSide : 0); }
    int wholeHeight() const { return m_height + (framed() ? kTop + kBottom : 0); }
    double skinScale() const { return unit() * 900 / kUsualHeight; }   // as large as the windows of the game
    Canvas canvas() const { return {m_pixels, scaled(wholeWidth()), scaled(wholeHeight())}; }
    RECT closeButton() const;
    void drawSkinBox(const RECT &pixels, SkinPart part);
    bool sign() const { return m_side == kCorner || m_side == kLeftCorner; }
    bool framed() const { return m_skinned && !sign(); }
    void moveTo(POINT mouse);
    void endMove();
    bool createImage();
    void drawCursor();
    bool keyMessage(UINT message, WPARAM wParam, LPARAM lParam);

    const int m_width, m_height;
    const char m_key;
    const Side m_side;
    const Kept m_kept;
    bool m_moving = false;
    POINT m_hold{}, m_at{};     // while it is moved: the mouse in the window, and the window on the output
    bool m_open = false, m_dirty = true, m_skinned = false;
    int m_wheel = 0;        // part of a step
    int m_ownButtons = 0;   // MK_ flags of the buttons pressed on the window
    bool m_dropCharacter = false;   // of a key that takeKey has used
    WPARAM m_ownKey = 0;    // key pressed for the window and not released yet
    bool m_swallowed[256]{};    // keys pressed while typing and not released yet
    HBITMAP m_bitmap = nullptr;
    HGDIOBJ m_noBitmap = nullptr;
    uint32_t *m_pixels = nullptr;
    std::vector<uint32_t> m_empty;      // the window of the game without content
};
