#include "panel.h"
#include "flames.h"
#include "hd_images.h"
#include "hd_world.h"
#include "layers.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

namespace {

constexpr RECT kReset{270, 78, 340, 106}, kZoomTrack{24, 88, 246, 96}, kSwitch{270, 124, 340, 152}, kDetailTrack{24, 192, 246, 200},
    kEffectsSwitch{270, 220, 340, 248}, kGlowTrack{24, 288, 246, 296},
    kFlameTrack{24, 334, 246, 342}, kFlickerTrack{24, 380, 246, 388}, kFlickerSwitch{270, 370, 340, 398}, kShadowTrack{24, 426, 246, 434}, kSizeTrack{24, 488, 246, 496};
constexpr double kSlowest = 0.25;
constexpr double kMinimum = 0.5, kMaximum = 2.0;

bool hdPossible() { return hdAvailable() && zoomAvailable(); }

class SettingsPanel final : public PanelWindow {
public:
    SettingsPanel() : PanelWindow(360, 548, 'Z', kMiddle) {}

    void flash() {
        if (isOpen()) return;
        m_flashUntil = std::max<DWORD>(1, GetTickCount() + 1500);
        redraw();
    }
    void stopFlash() { m_flashUntil = 0; }

private:
    enum Slider { kNone, kZoom, kDetail, kGlow, kFlame, kFlicker, kShadow, kSize };

    bool visible() override { return isOpen() || (m_flashUntil && static_cast<int>(m_flashUntil - GetTickCount()) > 0); }

    // The slider is logarithmic, so 100 % sits in the middle and both directions feel alike.
    static double zoomPart() { return std::log(currentZoom() / kMinimum) / std::log(kMaximum / kMinimum); }

    void drag() override {
        if (m_dragging == kNone) return;
        const RECT track = scaled(m_dragging == kZoom ? kZoomTrack : m_dragging == kDetail ? kDetailTrack : m_dragging == kGlow ? kGlowTrack : m_dragging == kFlame ? kFlameTrack : m_dragging == kFlicker ? kFlickerTrack : m_dragging == kShadow ? kShadowTrack : kSizeTrack);
        const double part = std::clamp(double(m_mouse.x - track.left) / (track.right - track.left), 0.0, 1.0);
        if (m_dragging == kZoom) setZoom(kMinimum * std::pow(kMaximum / kMinimum, part));
        else if (m_dragging == kDetail) setHdDetail(part);
        else if (m_dragging == kGlow) setGlowStrength(part);
        else if (m_dragging == kFlame) setFlameSpeed(kSlowest + part * (1 - kSlowest));
        else if (m_dragging == kFlicker) setLightFlicker(part);
        else if (m_dragging == kShadow) setShadowSoftness(part);
        else m_size = static_cast<int>(std::lround((kSmallestInterface + part * (kLargestInterface - kSmallestInterface)) / 5)) * 5;
        redraw();
    }

    void release() override {
        if (m_dragging != kNone) redraw();
        if (m_dragging == kSize) setInterfaceSize(m_size);     // once, it writes a file of the game
        m_dragging = kNone;
    }

    void press() override {
        auto onSlider = [this](const RECT &track) {
            RECT r = scaled(track);
            InflateRect(&r, scaled(10), scaled(12));
            return inside(r);
        };
        if (over(kReset)) {
            setZoom(1.0);
        } else if (onSlider(kZoomTrack)) {
            m_dragging = kZoom;
            drag();
        } else if (hdPossible() && over(kSwitch)) {
            setHdEnabled(!hdEnabled());
        } else if (hdPossible() && onSlider(kDetailTrack)) {
            m_dragging = kDetail;
            drag();
        } else if (hdPossible() && hdEnabled() && over(kEffectsSwitch)) {
            setEffectsEnabled(!effectsEnabled());
        } else if (hdPossible() && hdEnabled() && effectsEnabled() && onSlider(kGlowTrack)) {
            m_dragging = kGlow;
            drag();
        } else if (hdPossible() && hdEnabled() && effectsEnabled() && flamesAvailable() && onSlider(kFlameTrack)) {
            m_dragging = kFlame;
            drag();
        } else if (hdPossible() && hdEnabled() && effectsEnabled() && flamesAvailable() && over(kFlickerSwitch)) {
            setLightFlickers(!g_settings.flicker);
        } else if (hdPossible() && hdEnabled() && effectsEnabled() && flamesAvailable() && onSlider(kFlickerTrack)) {
            m_dragging = kFlicker;
            drag();
        } else if (hdPossible() && hdEnabled() && effectsEnabled() && onSlider(kShadowTrack)) {
            m_dragging = kShadow;
            drag();
        } else if (zoomAvailable() && onSlider(kSizeTrack)) {
            m_dragging = kSize;
            drag();
        }
    }

    bool outdated() override {
        const Shown now{currentZoom(), hdDetail(), glowStrength(), hdEnabled(), hdAvailable(), effectsEnabled(), flameSpeed(), shadowSoftness(), lightFlicker(), g_settings.flicker};
        const bool changed = now.zoom != m_shown.zoom || now.detail != m_shown.detail || now.hd != m_shown.hd ||
                             now.available != m_shown.available || now.glow != m_shown.glow || now.effects != m_shown.effects || now.flames != m_shown.flames ||
                             now.shadows != m_shown.shadows || now.flicker != m_shown.flicker || now.flickers != m_shown.flickers;
        m_shown = now;
        return changed;
    }

    void drawSlider(const RECT &units, double part, Slider which) {
        const RECT track = scaled(units);
        box(track, kGroove);
        const int knob = track.left + static_cast<int>(std::lround(part * (track.right - track.left)));
        const RECT grip{knob - scaled(6), track.top - scaled(8), knob + scaled(6), track.bottom + scaled(8)};
        box(grip, m_dragging == which || (m_dragging == kNone && inside(grip)) ? kButtonHot : kButton);
    }

    void drawHd() {
        text(tr(L"HD textures", L"HD-Texturen"), {24, 122, 260, 154}, 20, DT_LEFT);
        if (!hdPossible()) {
            text(packsAvailable() ? tr(L"Not available", L"Nicht verfügbar") : tr(L"No HD packs found", L"Keine HD-Pakete gefunden"), {24, 160, 340, 190}, 15, DT_LEFT);
            return;
        }
        button(kSwitch, hdEnabled() ? tr(L"On", L"An") : tr(L"Off", L"Aus"));
        if (!hdEnabled()) SetTextColor(m_dc, kFrame);
        wchar_t value[16];
        swprintf(value, 16, L"%d %%", static_cast<int>(std::lround(hdDetail() * 100)));
        text(tr(L"Detail", L"Detailstärke"), {24, 158, 180, 180}, 13, DT_LEFT);
        text(value, {180, 158, 246, 180}, 13, DT_RIGHT);
        SetTextColor(m_dc, kText);
        drawSlider(kDetailTrack, hdDetail(), kDetail);
        drawEffects();
    }

    // They need the HD picture of the world.
    void drawEffects() {
        text(tr(L"Effects", L"Effekte"), {24, 218, 260, 250}, 20, DT_LEFT);
        if (!hdEnabled()) {
            text(tr(L"Only with HD textures", L"Nur mit HD-Texturen"), {24, 256, 340, 286}, 15, DT_LEFT);
            return;
        }
        button(kEffectsSwitch, effectsEnabled() ? tr(L"On", L"An") : tr(L"Off", L"Aus"));
        if (!effectsEnabled()) SetTextColor(m_dc, kFrame);
        wchar_t value[16];
        swprintf(value, 16, L"%d %%", static_cast<int>(std::lround(glowStrength() * 100)));
        text(tr(L"Glow of fire and magic", L"Leuchten von Feuer und Magie"), {24, 254, 200, 276}, 13, DT_LEFT);
        text(value, {180, 254, 246, 276}, 13, DT_RIGHT);
        if (flamesAvailable()) {
            swprintf(value, 16, L"%d %%", static_cast<int>(std::lround(flameSpeed() * 100)));
            text(tr(L"Speed of flames", L"Tempo der Flammen"), {24, 300, 200, 322}, 13, DT_LEFT);
            text(value, {180, 300, 246, 322}, 13, DT_RIGHT);
            if (!g_settings.flicker) SetTextColor(m_dc, kFrame);
            swprintf(value, 16, L"%d %%", static_cast<int>(std::lround(lightFlicker() * 100)));
            text(tr(L"Flicker of the light", L"Flackern des Lichts"), {24, 346, 200, 368}, 13, DT_LEFT);
            text(value, {180, 346, 246, 368}, 13, DT_RIGHT);
            if (effectsEnabled()) SetTextColor(m_dc, kText);
        }
        swprintf(value, 16, L"%d %%", static_cast<int>(std::lround(shadowSoftness() * 100)));
        text(tr(L"Softness of shadows", L"Weichheit der Schatten"), {24, 392, 200, 414}, 13, DT_LEFT);
        text(value, {180, 392, 246, 414}, 13, DT_RIGHT);
        SetTextColor(m_dc, kText);
        drawSlider(kGlowTrack, glowStrength(), kGlow);
        drawSlider(kShadowTrack, shadowSoftness(), kShadow);
        if (flamesAvailable()) drawSlider(kFlameTrack, (flameSpeed() - kSlowest) / (1 - kSlowest), kFlame);
        if (flamesAvailable()) {
            drawSlider(kFlickerTrack, lightFlicker(), kFlicker);
            if (effectsEnabled()) button(kFlickerSwitch, g_settings.flicker ? tr(L"On", L"An") : tr(L"Off", L"Aus"));
        }
    }

    void drawSize() {
        const int size = m_dragging == kSize ? m_size : wantedInterfaceSize();
        text(tr(L"Interface", L"Oberfläche"), {24, 450, 200, 478}, 20, DT_LEFT);
        wchar_t value[16];
        swprintf(value, 16, L"%d %%", size);
        text(value, {180, 452, 246, 478}, 13, DT_RIGHT);
        drawSlider(kSizeTrack, double(size - kSmallestInterface) / (kLargestInterface - kSmallestInterface), kSize);
        if (size != interfaceSize())
            text(tr(L"Takes effect when the game starts again", L"Gilt ab dem nächsten Start des Spiels"), {24, 502, 340, 522}, 12, DT_LEFT);
    }

    void draw() override {
        text(L"Zoom", {24, 10, 160, 38}, 20, DT_LEFT);
        if (!zoomAvailable()) {
            text(tr(L"Not available in this version", L"In dieser Spielversion nicht verfügbar"), {24, 60, 340, 100}, 15, DT_LEFT);
        } else {
            wchar_t value[16];
            swprintf(value, 16, L"%d %%", static_cast<int>(std::lround(currentZoom() * 100)));
            text(value, {160, 10, 300, 38}, 20, DT_RIGHT);
            text(tr(L"further away", L"weiter weg"), {24, 48, 134, 72}, 13, DT_LEFT);
            text(tr(L"closer", L"näher heran"), {136, 48, 246, 72}, 13, DT_RIGHT);
            const RECT track = scaled(kZoomTrack);
            const int middle = (track.left + track.right) / 2;
            fill({middle, track.bottom, middle + std::max(1, scaled(1)), track.bottom + scaled(6)}, kFrame);
            drawSlider(kZoomTrack, zoomPart(), kZoom);
            button(kReset, L"100 %");
        }
        drawHd();
        if (zoomAvailable()) drawSize();
        text(isOpen() ? tr(L"Close: Ctrl+Z or Esc", L"Schließen: Strg+Z oder Esc") : tr(L"Settings: Ctrl+Z", L"Einstellen: Strg+Z"), {24, 522, 340, 544}, 11, DT_LEFT);
    }

    struct Shown { double zoom = 0, detail = -1, glow = -1; bool hd = false, available = false, effects = false; double flames = -1, shadows = -1, flicker = -1; bool flickers = false; } m_shown;
    Slider m_dragging = kNone;
    int m_size = 100;       // while its slider is dragged
    DWORD m_flashUntil = 0;
};

SettingsPanel g_settingsPanel;
PanelWindow *g_shownLast = nullptr;

} // namespace

void togglePanel() {
    g_settingsPanel.stopFlash();
    g_settingsPanel.toggle();
    if (g_settingsPanel.isOpen() && cheatPanel().isOpen()) cheatPanel().toggle();
}

void toggleCheatPanel() {
    cheatPanel().toggle();
    if (cheatPanel().isOpen() && g_settingsPanel.isOpen()) g_settingsPanel.toggle();
}

void flashPanel() {
    if (!cheatPanel().isOpen()) g_settingsPanel.flash();
}

bool panelMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    const bool settingsOpen = g_settingsPanel.isOpen(), cheatsOpen = cheatPanel().isOpen();
    const bool first = g_settingsPanel.message(message, wParam, lParam), second = cheatPanel().message(message, wParam, lParam);
    if (settingsOpen != g_settingsPanel.isOpen()) g_settingsPanel.stopFlash();
    // One window at a time: opening one closes the other.
    if (!settingsOpen && g_settingsPanel.isOpen() && cheatPanel().isOpen()) cheatPanel().toggle();
    if (!cheatsOpen && cheatPanel().isOpen() && g_settingsPanel.isOpen()) g_settingsPanel.toggle();
    return first || second;
}

PanelImage panelImage(SIZE output) {
    PanelWindow *const shown = cheatPanel().isOpen() ? &cheatPanel() : &g_settingsPanel;
    PanelImage image = shown->image(output);
    if (!image.pixels) return image;
    image.changed |= shown != g_shownLast;  // both share one texture
    g_shownLast = shown;
    return image;
}
