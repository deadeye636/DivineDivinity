#include "panel.h"
#include "autosave.h"
#include "dusk_light.h"
#include "flames.h"
#include "game_windows.h"
#include "hd_images.h"
#include "hd_world.h"
#include "layers.h"
#include "motion.h"
#include "presenter.h"
#include "trade_window.h"
#include "weather.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr double kSlowest = 0.25;               // of the flames
constexpr double kMinimum = 0.5, kMaximum = 2.0;    // zoom
constexpr int kLeastMemory = 512, kMostMemory = 2560, kMemoryStep = 128;

bool always() { return true; }
bool hdPossible() { return hdAvailable() && zoomAvailable(); }
bool hdShown() { return hdPossible() && hdEnabled(); }
bool effectsShown() { return hdShown() && effectsEnabled(); }
bool flamesShown() { return effectsShown() && flamesAvailable(); }
bool rainShown() { return effectsShown() && rainAvailable(); }

std::wstring percent(double value) { return std::to_wstring(std::lround(value * 100)) + L" %"; }

// Steps of five percent.
void change(double *setting, double part, const char *name) {
    part = std::round(part * 20) / 20;
    if (part == *setting) return;
    *setting = part;
    saveSetting(name, static_cast<int>(std::lround(part * 100)));
}

// One entry of a list that opens below its button.
struct Choice { int value; const wchar_t *english, *german; };

// One line of a page: a slider, a number to type in, a switch, or one of the first two with a switch, or a list.
struct Row {
    const wchar_t *english, *german;
    bool (*usable)();                                   // else it is grey and does nothing
    double (*part)() = nullptr;                         // of the slider, 0 to 1
    void (*slide)(double) = nullptr;
    std::wstring (*shown)() = nullptr;                  // the value of the slider; percent of `part` if missing
    bool (*on)() = nullptr;
    void (*turn)(bool) = nullptr;
    double usualPart = 0.5;
    bool usuallyOn = true;
    bool atRelease = false;                             // the slider takes effect when it is let go
    const Choice *choices = nullptr;
    int count = 0, usualChoice = 0;
    int (*chosen)() = nullptr;
    void (*choose)(int) = nullptr;
    int (*number)() = nullptr;                          // typed in, up to three digits
    void (*enter)(int) = nullptr;
    int usualNumber = 0;
};

template <bool Settings::*Setting> bool isOn() { return g_settings.*Setting; }
template <double Settings::*Setting> double partOf() { return g_settings.*Setting; }

double memoryPart() { return std::clamp(double(g_settings.hdMemory - kLeastMemory) / (kMostMemory - kLeastMemory), 0.0, 1.0); }
void setMemory(double part) {
    const int memory = kLeastMemory + static_cast<int>(std::lround(part * (kMostMemory - kLeastMemory) / kMemoryStep)) * kMemoryStep;
    if (memory == g_settings.hdMemory) return;
    g_settings.hdMemory = memory;
    saveSetting("hd_memory_mb", memory);
}

void setAutosaveMinutes(int minutes) {
    minutes = std::clamp(minutes, kFewestMinutes, kMostMinutes);
    if (minutes == g_settings.autosaveMinutes) return;
    g_settings.autosaveMinutes = minutes;
    saveSetting("autosave_minutes", minutes);
}

void setTradeColumns(double part) {
    const int columns = 1 + static_cast<int>(std::lround(part * 2));
    if (columns == g_settings.tradeColumns) return;
    g_settings.tradeColumns = columns;
    saveSetting("trade_columns", columns);
}

int g_window = 75;      // size for the switch, in percent of the monitor
int windowSize() { return wantedWindow() ? std::clamp(wantedWindow(), kSmallestWindow, kLargestWindow) : g_window; }

const Row kPicture[] = {
    // The slider is logarithmic, so 100 % sits in the middle and both directions feel alike.
    {L"Zoom", L"Zoom", zoomAvailable, [] { return std::log(currentZoom() / kMinimum) / std::log(kMaximum / kMinimum); },
     [](double part) { setZoom(kMinimum * std::pow(kMaximum / kMinimum, part)); }, [] { return percent(currentZoom()); }},
    {L"HD textures", L"HD-Texturen", hdPossible, nullptr, nullptr, nullptr, hdEnabled, setHdEnabled},
    {L"Detail of the textures", L"Details der Texturen", hdShown, hdDetail, setHdDetail, nullptr, nullptr, nullptr, 1},
    {L"Texture memory", L"Texturspeicher", hdShown, memoryPart, setMemory, [] { return std::to_wstring(g_settings.hdMemory) + L" MB"; }, nullptr,
     nullptr, 0.5},
    {L"Size of the interface", L"Größe der Oberfläche", zoomAvailable,
     [] { return double(wantedInterfaceSize() - kSmallestInterface) / (kLargestInterface - kSmallestInterface); },
     [](double part) { setInterfaceSize(static_cast<int>(std::lround((kSmallestInterface + part * (kLargestInterface - kSmallestInterface)) / 5)) * 5); },
     nullptr, nullptr, nullptr, 40.0 / 65, true, true},
    {L"Trade window height", L"Händlerfenster: Höhe", tradeWindowAvailable, partOf<&Settings::tradeHeight>,
     [](double part) { change(&g_settings.tradeHeight, part, "trade_height"); }, nullptr, nullptr, nullptr, 0.4},
    {L"Trade window columns", L"Händlerfenster: Spalten", tradeColumnsAvailable, [] { return (g_settings.tradeColumns - 1) / 2.0; }, setTradeColumns,
     [] { return std::to_wstring(g_settings.tradeColumns); }},
    {L"Play in a window", L"Im Fenster spielen", always, [] { return double(windowSize() - kSmallestWindow) / (kLargestWindow - kSmallestWindow); },
     [](double part) {
         g_window = static_cast<int>(std::lround((kSmallestWindow + part * (kLargestWindow - kSmallestWindow)) / 5)) * 5;
         if (wantedWindow()) setWantedWindow(g_window);
     },
     [] { return percent(windowSize() / 100.0); }, [] { return wantedWindow() != 0; }, [](bool on) { g_window = windowSize(); setWantedWindow(on ? g_window : 0); }, 25.0 / 35, false},
    {L"Wait for the monitor (VSync)", L"Auf Monitor warten (VSync)", always, nullptr, nullptr, nullptr, [] { return g_settings.syncInterval != 0; },
     [](bool on) { g_settings.syncInterval = on; saveSetting("vsync", on); }},
    {L"Power-saving graphics card", L"Stromsparende Grafikkarte", always, nullptr, nullptr, nullptr, isOn<&Settings::integratedGpu>,
     [](bool on) { g_settings.integratedGpu = on; saveSetting("integrated_gpu", on); }, 0.5, false},
};
const Row kEffects[] = {
    {L"All effects", L"Alle Effekte", hdShown, nullptr, nullptr, nullptr, effectsEnabled, setEffectsEnabled},
    {L"Glow of fire and magic", L"Leuchten von Feuer und Magie", effectsShown, glowStrength, setGlowStrength},
    {L"Speed of flames", L"Tempo der Flammen", flamesShown, [] { return (flameSpeed() - kSlowest) / (1 - kSlowest); },
     [](double part) { setFlameSpeed(kSlowest + part * (1 - kSlowest)); }, [] { return percent(flameSpeed()); }, nullptr, nullptr, 1.0 / 3},
    {L"Soft shadows", L"Weiche Schatten", effectsShown, shadowSoftness, setShadowSoftness},
    {L"Flicker of the light", L"Flackern des Lichts", flamesShown, lightFlicker, setLightFlicker, nullptr, isOn<&Settings::flicker>,
     [](bool on) { g_settings.flicker = on; saveSetting("flicker", on); }},
    {L"Relief in the light", L"Relief im Lampenlicht", effectsShown, partOf<&Settings::reliefStrength>,
     [](double part) { change(&g_settings.reliefStrength, part, "relief_strength"); }, nullptr, isOn<&Settings::relief>,
     [](bool on) { g_settings.relief = on; saveSetting("relief", on); }},
    {L"Sparks", L"Funken", flamesShown, partOf<&Settings::sparksStrength>, [](double part) { change(&g_settings.sparksStrength, part, "sparks_strength"); }, nullptr,
     isOn<&Settings::sparks>, [](bool on) { g_settings.sparks = on; saveSetting("sparks", on); }},
    {L"Fog", L"Nebel", effectsShown, partOf<&Settings::fogStrength>, [](double part) { change(&g_settings.fogStrength, part, "fog_strength"); }, nullptr,
     isOn<&Settings::fog>, [](bool on) { g_settings.fog = on; saveSetting("fog", on); }},
    {L"Rain", L"Regen", rainShown, partOf<&Settings::rainStrength>, [](double part) { change(&g_settings.rainStrength, part, "rain_strength"); }, nullptr,
     isOn<&Settings::rain>, [](bool on) { g_settings.rain = on; saveSetting("rain", on); }},
    {L"Water", L"Wasser", rainShown, partOf<&Settings::waterStrength>, [](double part) { change(&g_settings.waterStrength, part, "water_strength"); }, nullptr,
     isOn<&Settings::water>, [](bool on) { g_settings.water = on; saveSetting("water", on); }},
    {L"Colours of the day", L"Farben der Tageszeit", rainShown, partOf<&Settings::moodStrength>, [](double part) { change(&g_settings.moodStrength, part, "mood_strength"); },
     nullptr, isOn<&Settings::mood>, [](bool on) { g_settings.mood = on; saveSetting("mood", on); }},
    {L"Smooth motion", L"Flüssige Bewegung", flamesShown, nullptr, nullptr, nullptr, isOn<&Settings::smoothMotion>,
     [](bool on) { g_settings.smoothMotion = on; saveSetting("smooth_motion", on); }},
};
const Choice kSpeeds[] = {{30, L"30 ticks/s: calm", L"30 Takte/s: ruhig"}, {35, L"35 ticks/s", L"35 Takte/s"}, {kUsualSpeed, L"40 ticks/s: original", L"40 Takte/s: Original"},
                          {45, L"45 ticks/s", L"45 Takte/s"}, {50, L"50 ticks/s: fast", L"50 Takte/s: schnell"}};
const Row kGame[] = {
    {L"Game speed", L"Spieltempo", speedAdjustable, nullptr, nullptr, nullptr, nullptr, nullptr, 0, true, false,
     kSpeeds, int(std::size(kSpeeds)), kUsualSpeed, [] { return g_settings.gameSpeed; }, setGameSpeed},
    {L"Autosave (minutes)", L"Autosave (Minuten)", autosaveAvailable, nullptr, nullptr, nullptr, isOn<&Settings::autosave>,
     [](bool on) { g_settings.autosave = on; saveSetting("autosave", on); }, 0, false, false, nullptr, 0, 0, nullptr, nullptr,
     [] { return g_settings.autosaveMinutes; }, setAutosaveMinutes, kUsualMinutes},
    {L"Autosave during a fight", L"Autosave auch im Kampf", autosaveAvailable, nullptr, nullptr, nullptr, isOn<&Settings::autosaveInFight>,
     [](bool on) { g_settings.autosaveInFight = on; saveSetting("autosave_in_fight", on); }, 0, false},
    {L"ESC closes windows first", L"ESC schließt zuerst Fenster", always, nullptr, nullptr, nullptr, isOn<&Settings::escCloses>,
     [](bool on) { g_settings.escCloses = on; saveKeySetting("esc_closes_windows", on); }},
    {L"Cheats (Ctrl+H)", L"Cheats (Strg+H)", always, nullptr, nullptr, nullptr, isOn<&Settings::cheats>,
     [](bool on) { g_settings.cheats = on; saveSetting("cheats", on); }, 0.5, false},
    {L"Show the time", L"Uhrzeit anzeigen", rainAvailable, nullptr, nullptr, nullptr, isOn<&Settings::clock>,
     [](bool on) { g_settings.clock = on; saveSetting("clock", on); }, 0.5, false},
    {L"Long dusk", L"Lange Dämmerung", duskAdjustable, nullptr, nullptr, nullptr, isOn<&Settings::longDusk>,
     [](bool on) { g_settings.longDusk = on; saveSetting("long_dusk", on); }},
};

struct Page { const wchar_t *english, *german; const Row *rows; int count; };
const Page kPages[] = {{L"Picture", L"Bild", kPicture, int(std::size(kPicture))}, {L"Effects", L"Effekte", kEffects, int(std::size(kEffects))},
                       {L"Game", L"Spiel", kGame, int(std::size(kGame))}};
constexpr int kPageCount = 3, kGamePage = 2;

constexpr RECT tab(int page) { return {24 + 98 * page, 12, 118 + 98 * page, 40}; }
constexpr int rowTop(int row) { return 56 + 38 * row; }
constexpr RECT rowTrack(int row) { return {24, rowTop(row) + 23, 246, rowTop(row) + 29}; }
constexpr RECT rowSwitch(int row) { return {270, rowTop(row) + 4, 340, rowTop(row) + 30}; }
constexpr RECT rowNumber(int row) { return {208, rowTop(row) + 4, 260, rowTop(row) + 30}; }
constexpr RECT rowList(int row) { return {144, rowTop(row) + 4, 340, rowTop(row) + 30}; }
constexpr RECT listEntry(int row, int entry) { return {144, rowTop(row) + 32 + 30 * entry, 340, rowTop(row) + 58 + 30 * entry}; }
constexpr RECT kKeyButton{200, rowTop(int(std::size(kGame))) + 4, 340, rowTop(int(std::size(kGame))) + 30};
constexpr RECT kUsualButton{200, 520, 340, 546};

std::wstring keyName(int key) {
    if (!key) return tr(L"none", L"keine");
    wchar_t name[32]{};
    const UINT code = MapVirtualKeyW(key, MAPVK_VK_TO_VSC);
    if (!code || !GetKeyNameTextW(static_cast<LONG>(code << 16), name, 32)) return std::to_wstring(key);
    return name;
}

class SettingsPanel final : public PanelWindow {
public:
    SettingsPanel() : PanelWindow(360, 556, 'Z', kMiddle, {&g_settings.settingsPlace, "settings_x", "settings_y"}) {}

    void stopWaiting() {
        m_waiting = false;
        m_list = -1;
        enterNumber();
    }

    // After a click into the game, which would not get a key otherwise.
    void leaveField() {
        if (m_field < 0) return;
        enterNumber();
        redraw();
    }

private:
    const Page &page() const { return kPages[m_page]; }

    void grabbed() override {
        stopWaiting();
        redraw();
    }

    bool holdable() const override {
        for (int i = 0; i < kPageCount; ++i)
            if (over(tab(i))) return false;
        return PanelWindow::holdable();
    }

    void drag() override {
        if (m_dragging < 0) return;
        const RECT track = scaled(rowTrack(m_dragging));
        m_part = std::clamp(double(m_mouse.x - track.left) / (track.right - track.left), 0.0, 1.0);
        const Row &row = page().rows[m_dragging];
        if (!row.atRelease) row.slide(m_part);
        redraw();
    }

    void release() override {
        if (m_dragging < 0) return;
        const Row &row = page().rows[m_dragging];
        if (row.atRelease) row.slide(m_part);   // once, it writes a file of the game
        m_dragging = -1;
        redraw();
    }

    void press() override {
        redraw();
        m_waiting = false;
        enterNumber();
        if (const int list = std::exchange(m_list, -1); list >= 0) {    // the open list covers what is below
            const Row &row = page().rows[list];
            for (int i = 0; i < row.count; ++i)
                if (over(listEntry(list, i))) row.choose(row.choices[i].value);
            return;
        }
        for (int i = 0; i < kPageCount; ++i)
            if (over(tab(i))) m_page = i;
        if (over(kUsualButton)) {
            for (int i = 0; i < page().count; ++i) {
                const Row &row = page().rows[i];
                if (row.slide) row.slide(row.usualPart);
                if (row.turn) row.turn(row.usuallyOn);
                if (row.choose) row.choose(row.usualChoice);
                if (row.enter) row.enter(row.usualNumber);
            }
            if (m_page == kGamePage) {
                setKey(VK_SPACE);
                usualPlaces();
            }
            return;
        }
        if (m_page == kGamePage && over(kKeyButton)) m_waiting = true;
        for (int i = 0; i < page().count; ++i) {
            const Row &row = page().rows[i];
            if (!row.usable()) continue;
            if (row.choices && over(rowList(i))) {
                m_list = i;
                return;
            }
            if (row.number && over(rowNumber(i))) {
                m_field = i;
                m_digits.clear();
                return;
            }
            if (row.turn && over(rowSwitch(i))) {
                row.turn(!row.on());
                return;
            }
            RECT r = scaled(rowTrack(i));
            InflateRect(&r, scaled(10), scaled(10));
            if (!row.slide || !inside(r)) continue;
            m_dragging = i;
            drag();
            return;
        }
    }

    // Takes over what was typed. Without a digit the number stays.
    void enterNumber() {
        const int field = std::exchange(m_field, -1);
        if (field >= 0 && !m_digits.empty()) page().rows[field].enter(std::stoi(m_digits));
    }

    void type(char character) override {
        if (m_field < 0) return;
        if (character == '\b' && !m_digits.empty()) m_digits.pop_back();
        if (character >= '0' && character <= '9' && m_digits.size() < 3) m_digits += character;
        redraw();
    }

    // The next key empties containers, the one for backspace switches that off.
    bool typing() const override { return m_waiting || m_field >= 0; }
    bool takeKey(int key) override {
        if (m_field >= 0 && key == VK_RETURN) {
            enterNumber();
            redraw();
            return true;
        }
        if (m_field >= 0) return GetKeyState(VK_CONTROL) < 0;   // Ctrl+H would be a backspace
        if (!m_waiting) return false;
        if (key == VK_CONTROL || key == VK_SHIFT || key == VK_MENU || GetKeyState(VK_CONTROL) < 0) return true;
        setKey(key == VK_BACK ? 0 : key);
        m_waiting = false;
        redraw();
        return true;
    }
    static void setKey(int key) {
        g_settings.takeAllKey = key;
        saveKeySetting("take_all", key);
    }

    static void usualPlaces() {
        g_settings.settingsPlace = g_settings.cheatsPlace = {-1, -1};
        for (const char *key : {"settings_x", "settings_y", "cheats_x", "cheats_y"}) saveSetting(key, -1);
    }

    bool outdated() override {
        std::vector<double> now{double(m_page), double(hdAvailable()), double(autosaveFailed())};
        for (int i = 0; i < page().count; ++i) {
            const Row &row = page().rows[i];
            now.push_back(row.usable());
            now.push_back(row.part ? row.part() : 0);
            now.push_back(row.on && row.on());
            now.push_back(row.chosen ? row.chosen() : 0);
            now.push_back(row.number ? row.number() : 0);
        }
        const bool changed = now != m_shown;
        m_shown = now;
        return changed;
    }

    void drawRow(int i) {
        const Row &row = page().rows[i];
        const bool usable = row.usable(), on = !row.on || row.on();
        SetTextColor(m_dc, usable && (on || !row.part) ? kText : kFrame);
        const int top = rowTop(i) + (row.part ? 0 : 6);
        text(tr(row.english, row.german), {24, top, row.choices ? 140 : row.number ? 206 : row.part ? 200 : 266, top + 20}, 13, DT_LEFT);
        if (row.part) {
            const bool dragged = m_dragging == i;
            const double part = dragged && row.atRelease ? m_part : row.part();
            const std::wstring value = row.atRelease && !dragged ? percent(wantedInterfaceSize() / 100.0) : row.shown ? row.shown() : dragged && row.atRelease ? percent((kSmallestInterface + std::round(part * (kLargestInterface - kSmallestInterface) / 5) * 5) / 100)
                                                                              : percent(part);
            text(value.c_str(), {180, top, 246, top + 20}, 13, DT_RIGHT);
            const RECT track = scaled(rowTrack(i));
            box(track, kGroove);
            const int knob = track.left + static_cast<int>(std::lround(std::clamp(part, 0.0, 1.0) * (track.right - track.left)));
            const RECT grip{knob - scaled(6), track.top - scaled(6), knob + scaled(6), track.bottom + scaled(6)};
            box(grip, dragged || (m_dragging < 0 && inside(grip)) ? kButtonHot : kButton);
        }
        SetTextColor(m_dc, kText);
        if (row.on && usable) button(rowSwitch(i), on ? tr(L"On", L"An") : tr(L"Off", L"Aus"));
        if (row.number && usable) {
            const bool typed = m_field == i;
            box(scaled(rowNumber(i)), kGroove);
            text(typed ? (std::wstring(m_digits.begin(), m_digits.end()) + L"|").c_str() : std::to_wstring(row.number()).c_str(), rowNumber(i), 14, DT_CENTER);
        }
        if (!row.choices || !usable) return;
        std::wstring label = std::to_wstring(row.chosen());     // a value of its own in the file
        for (int c = 0; c < row.count; ++c)
            if (row.choices[c].value == row.chosen()) label = tr(row.choices[c].english, row.choices[c].german);
        button(rowList(i), label.c_str());
    }

    void drawList() {
        if (m_list < 0) return;
        const Row &row = page().rows[m_list];
        const RECT first = listEntry(m_list, 0), last = listEntry(m_list, row.count - 1);
        box(scaled(RECT{first.left - 4, first.top - 4, last.right + 4, last.bottom + 4}), kBack);
        for (int c = 0; c < row.count; ++c) button(listEntry(m_list, c), tr(row.choices[c].english, row.choices[c].german), row.choices[c].value == row.chosen());
    }

    void draw() override {
        for (int i = 0; i < kPageCount; ++i) button(tab(i), tr(kPages[i].english, kPages[i].german), i == m_page);
        for (int i = 0; i < page().count; ++i) drawRow(i);
        const int below = rowTop(page().count) + 4;
        if (m_page == kGamePage) {
            text(tr(L"Key that empties a container", L"Taste zum Ausräumen"), {24, kKeyButton.top + 2, 196, kKeyButton.bottom}, 13, DT_LEFT);
            button(kKeyButton, m_waiting ? tr(L"press a key", L"Taste drücken") : keyName(g_settings.takeAllKey).c_str(), m_waiting);
            text(tr(L"Backspace: no key", L"Rücktaste: keine Taste"), {24, kKeyButton.bottom + 6, 340, kKeyButton.bottom + 24}, 11, DT_LEFT);
        }
        if (m_page == kGamePage && autosaveFailed())
            text(tr(L"The last autosave failed. Is the disk full?", L"Letzter Autosave fehlgeschlagen. Platte voll?"), {24, kKeyButton.bottom + 30, 340, kKeyButton.bottom + 50}, 12, DT_LEFT);
        SetTextColor(m_dc, kFrame);
        const wchar_t *note = nullptr;
        if (!zoomAvailable()) note = tr(L"Zoom and HD need version 1.0.0.62 of the game", L"Zoom und HD brauchen Version 1.0.0.62 des Spiels");
        else if (!packsAvailable()) note = tr(L"No HD packs found, the effects work without them", L"Keine HD-Pakete gefunden, Effekte gehen trotzdem");
        if (note && m_page == 0) text(note, {24, below, 340, below + 20}, 12, DT_LEFT);
        if (m_page == 0 && tradeWindowAvailable())
            text(tr(L"Trade window: when it is opened the next time", L"Händlerfenster: ab dem nächsten Öffnen"), {24, 478, 340, 494}, 11, DT_LEFT);
        if (m_page != 1) text(tr(L"Window, interface, graphics card, cheats: from the next start", L"Fenster, Oberfläche, Grafikkarte, Cheats: ab dem nächsten Start"), {24, 494, 340, 514}, 11, DT_LEFT);
        SetTextColor(m_dc, kText);
        text(m_page == 1 && !hdShown() ? tr(L"Effects need HD textures: On", L"Effekte brauchen HD-Texturen: An")
             : tr(L"Close: Ctrl+Z or Esc", L"Schließen: Strg+Z / Esc"), {24, 524, 196, 546}, 11, DT_LEFT);
        button(kUsualButton, tr(L"Reset page", L"Zurücksetzen"));
        drawList();
    }

    std::vector<double> m_shown;    // all values, to notice changes
    int m_page = 0, m_dragging = -1;
    int m_list = -1;                // the row whose list is open
    double m_part = 0;              // of the slider while it is dragged
    int m_field = -1;               // the row whose number is typed in
    std::string m_digits;
    bool m_waiting = false;         // for the key that empties containers
};

// The zoom for a moment, after the mouse wheel.
class ZoomSign final : public PanelWindow {
public:
    ZoomSign() : PanelWindow(150, 40, 0, kCorner) {}
    void show() {
        m_until = std::max<DWORD>(1, GetTickCount() + 1500);
        redraw();
    }

private:
    bool visible() override { return m_until && static_cast<int>(m_until - GetTickCount()) > 0; }
    void press() override {}
    void draw() override { text((L"Zoom " + percent(currentZoom())).c_str(), {12, 0, 138, 40}, 18, DT_CENTER); }

    DWORD m_until = 0;
};

// The time of day in the game. A minute there takes a bit more than a second, so it goes in steps of ten.
class ClockSign final : public PanelWindow {
public:
    ClockSign() : PanelWindow(96, 40, 0, kLeftCorner) {}

    // Not above a window of the game. The size of the output is known from the picture before.
    bool covers() const {
        if (!m_output.cy) return false;
        const RECT r = place();
        const int height = g_settings.viewHeight;
        return !freePlace({MulDiv(r.left, height, m_output.cy), MulDiv(r.top, height, m_output.cy), MulDiv(r.right, height, m_output.cy), MulDiv(r.bottom, height, m_output.cy)});
    }

private:
    bool visible() override { return g_settings.clock && hourOfDay() >= 0; }
    void press() override {}
    bool outdated() override {
        const int now = static_cast<int>(hourOfDay() * 6) % (24 * 6);
        return std::exchange(m_shown, now) != now;
    }
    void draw() override {
        wchar_t time[8];
        swprintf(time, 8, L"%d:%02d", m_shown / 6, m_shown % 6 * 10);
        text(time, {8, 0, 88, 40}, 18, DT_CENTER);
    }

    int m_shown = -1;   // in steps of ten minutes
};

SettingsPanel g_settingsPanel;
ZoomSign g_zoomSign;
ClockSign g_clockSign;
PanelWindow *g_shownLast = nullptr;

} // namespace

void togglePanel() {
    g_settingsPanel.stopWaiting();
    g_settingsPanel.toggle();
    if (g_settingsPanel.isOpen() && cheatPanel().isOpen()) cheatPanel().toggle();
}

void toggleCheatPanel() {
    cheatPanel().toggle();
    if (cheatPanel().isOpen() && g_settingsPanel.isOpen()) togglePanel();
}

bool underPanel(POINT position) {
    for (const RECT &r : {g_settingsPanel.covered(), cheatPanel().covered()}) {
        if (IsRectEmpty(&r)) continue;
        const POINT first = outputToPicture({r.left, r.top}), last = outputToPicture({r.right, r.bottom});
        if (position.x >= first.x && position.x < last.x && position.y >= first.y && position.y < last.y) return true;
    }
    return false;
}

void showZoom() { g_zoomSign.show(); }

bool panelMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    const bool settingsOpen = g_settingsPanel.isOpen(), cheatsOpen = cheatPanel().isOpen();
    const bool first = g_settingsPanel.message(message, wParam, lParam), second = cheatPanel().message(message, wParam, lParam);
    if (settingsOpen != g_settingsPanel.isOpen()) g_settingsPanel.stopWaiting();
    // One window at a time: opening one closes the other.
    if (!settingsOpen && g_settingsPanel.isOpen() && cheatPanel().isOpen()) cheatPanel().toggle();
    if (!cheatsOpen && cheatPanel().isOpen() && g_settingsPanel.isOpen()) togglePanel();
    if (message == WM_LBUTTONDOWN && !first) g_settingsPanel.leaveField();
    return first || second;
}

PanelImage clockImage(SIZE output) {
    // Asked first: a new time that is drawn but not shown would be lost.
    return g_settings.clock && !g_clockSign.covers() ? g_clockSign.image(output) : PanelImage{};
}

PanelImage panelImage(SIZE output) {
    PanelWindow *const shown = cheatPanel().isOpen() ? &cheatPanel() : g_settingsPanel.isOpen() ? static_cast<PanelWindow *>(&g_settingsPanel) : &g_zoomSign;
    PanelImage image = shown->image(output);
    if (!image.pixels) return image;
    image.changed |= shown != g_shownLast;  // both share one texture
    g_shownLast = shown;
    return image;
}
