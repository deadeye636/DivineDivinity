#include "panel.h"
#include "flames.h"
#include "hd_images.h"
#include "hd_world.h"
#include "layers.h"
#include "weather.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <vector>

namespace {

constexpr RECT kReset{270, 78, 340, 106}, kZoomTrack{24, 88, 246, 96}, kSwitch{270, 124, 340, 152}, kDetailTrack{24, 192, 246, 200},
    kEffectsSwitch{270, 220, 340, 248}, kSizeTrack{24, 508, 246, 516};
constexpr double kSlowest = 0.25;
constexpr double kMinimum = 0.5, kMaximum = 2.0;

bool hdPossible() { return hdAvailable() && zoomAvailable(); }

// Steps of five percent.
void change(double *setting, double part, const char *name) {
    part = std::round(part * 20) / 20;
    if (part == *setting) return;
    *setting = part;
    saveSetting(name, static_cast<int>(std::lround(part * 100)));
}

// One line per effect: a slider, and a switch for some.
struct Effect {
    const wchar_t *english, *german;
    double least;               // what the left end of the slider stands for
    double (*part)();           // of the slider, 0 to 1
    void (*set)(double);
    bool (*available)();
    bool *enabled = nullptr;
    const char *name = nullptr; // of the switch in the settings
};
bool always() { return true; }
const Effect kEffects[] = {
    {L"Glow of fire and magic", L"Leuchten von Feuer und Magie", 0, glowStrength, setGlowStrength, always},
    {L"Speed of flames", L"Tempo der Flammen", kSlowest, [] { return (flameSpeed() - kSlowest) / (1 - kSlowest); },
     [](double part) { setFlameSpeed(kSlowest + part * (1 - kSlowest)); }, flamesAvailable},
    {L"Flicker of the light", L"Flackern des Lichts", 0, lightFlicker, setLightFlicker, flamesAvailable, &g_settings.flicker, "flicker"},
    {L"Fog", L"Nebel", 0, [] { return g_settings.fogStrength; }, [](double part) { change(&g_settings.fogStrength, part, "fog_strength"); }, always,
     &g_settings.fog, "fog"},
    {L"Rain", L"Regen", 0, [] { return g_settings.rainStrength; }, [](double part) { change(&g_settings.rainStrength, part, "rain_strength"); },
     rainAvailable, &g_settings.rain, "rain"},
    {L"Softness of shadows", L"Weichheit der Schatten", 0, shadowSoftness, setShadowSoftness, always},
};
constexpr int kRows = static_cast<int>(std::size(kEffects));
constexpr int rowTop(int row) { return 252 + 36 * row; }
constexpr RECT rowTrack(int row) { return {24, rowTop(row) + 22, 246, rowTop(row) + 28}; }
constexpr RECT rowSwitch(int row) { return {270, rowTop(row) + 5, 340, rowTop(row) + 31}; }

class SettingsPanel final : public PanelWindow {
public:
    SettingsPanel() : PanelWindow(360, 568, 'Z', kMiddle) {}

    void flash() {
        if (isOpen()) return;
        m_flashUntil = std::max<DWORD>(1, GetTickCount() + 1500);
        redraw();
    }
    void stopFlash() { m_flashUntil = 0; }

private:
    enum Slider { kNone, kZoom, kDetail, kSize, kFirstRow };    // then one per effect

    bool visible() override { return isOpen() || (m_flashUntil && static_cast<int>(m_flashUntil - GetTickCount()) > 0); }

    // The slider is logarithmic, so 100 % sits in the middle and both directions feel alike.
    static double zoomPart() { return std::log(currentZoom() / kMinimum) / std::log(kMaximum / kMinimum); }

    void drag() override {
        if (m_dragging == kNone) return;
        const RECT track = scaled(m_dragging == kZoom ? kZoomTrack : m_dragging == kDetail ? kDetailTrack : m_dragging == kSize ? kSizeTrack : rowTrack(m_dragging - kFirstRow));
        const double part = std::clamp(double(m_mouse.x - track.left) / (track.right - track.left), 0.0, 1.0);
        if (m_dragging == kZoom) setZoom(kMinimum * std::pow(kMaximum / kMinimum, part));
        else if (m_dragging == kDetail) setHdDetail(part);
        else if (m_dragging >= kFirstRow) kEffects[m_dragging - kFirstRow].set(part);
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
        } else if (zoomAvailable() && onSlider(kSizeTrack)) {
            m_dragging = kSize;
            drag();
        }
        if (m_dragging != kNone || !hdPossible() || !hdEnabled() || !effectsEnabled()) return;
        for (int i = 0; i < kRows; ++i) {
            const Effect &e = kEffects[i];
            if (!e.available()) continue;
            if (e.enabled && over(rowSwitch(i))) {
                *e.enabled = !*e.enabled;
                saveSetting(e.name, *e.enabled);
                return;
            }
            RECT r = scaled(rowTrack(i));
            InflateRect(&r, scaled(10), scaled(10));
            if (!inside(r)) continue;
            m_dragging = kFirstRow + i;
            drag();
            return;
        }
    }

    bool outdated() override {
        std::vector<double> now{currentZoom(), hdDetail(), double(hdEnabled()), double(hdAvailable()), double(effectsEnabled())};
        for (const Effect &e : kEffects) {
            now.push_back(e.part());
            now.push_back(e.enabled && *e.enabled);
        }
        const bool changed = now != m_shown;
        m_shown = now;
        return changed;
    }

    void drawSlider(const RECT &units, double part, int which) {
        const RECT track = scaled(units);
        box(track, kGroove);
        const int knob = track.left + static_cast<int>(std::lround(part * (track.right - track.left)));
        const RECT grip{knob - scaled(6), track.top - scaled(6), knob + scaled(6), track.bottom + scaled(6)};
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
        for (int i = 0; i < kRows; ++i) {
            const Effect &e = kEffects[i];
            if (!e.available()) continue;
            const bool on = effectsEnabled() && (!e.enabled || *e.enabled);
            SetTextColor(m_dc, on ? kText : kFrame);
            wchar_t value[16];
            swprintf(value, 16, L"%d %%", static_cast<int>(std::lround(e.least * 100 + e.part() * (100 - e.least * 100))));
            text(tr(e.english, e.german), {24, rowTop(i), 200, rowTop(i) + 18}, 13, DT_LEFT);
            text(value, {180, rowTop(i), 246, rowTop(i) + 18}, 13, DT_RIGHT);
            drawSlider(rowTrack(i), e.part(), kFirstRow + i);
            if (e.enabled && effectsEnabled()) button(rowSwitch(i), *e.enabled ? tr(L"On", L"An") : tr(L"Off", L"Aus"));
        }
        SetTextColor(m_dc, kText);
    }

    void drawSize() {
        const int size = m_dragging == kSize ? m_size : wantedInterfaceSize();
        text(tr(L"Interface", L"Oberfläche"), {24, 470, 200, 498}, 20, DT_LEFT);
        wchar_t value[16];
        swprintf(value, 16, L"%d %%", size);
        text(value, {180, 472, 246, 498}, 13, DT_RIGHT);
        drawSlider(kSizeTrack, double(size - kSmallestInterface) / (kLargestInterface - kSmallestInterface), kSize);
        if (size != interfaceSize())
            text(tr(L"Takes effect when the game starts again", L"Gilt ab dem nächsten Start des Spiels"), {24, 522, 340, 542}, 12, DT_LEFT);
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
        text(isOpen() ? tr(L"Close: Ctrl+Z or Esc", L"Schließen: Strg+Z oder Esc") : tr(L"Settings: Ctrl+Z", L"Einstellen: Strg+Z"), {24, 542, 340, 564}, 11, DT_LEFT);
    }

    std::vector<double> m_shown;    // all values, to notice changes
    int m_dragging = kNone;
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
