#include "settings.h"
#include "autosave.h"

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>

Settings g_settings;
HMODULE g_self;

std::string besideDll(const char *name) {
    char path[MAX_PATH];
    GetModuleFileNameA(g_self, path, MAX_PATH);
    std::string s(path);
    return s.substr(0, s.find_last_of('\\') + 1) + name;
}

// The line "language 2" in config.lcl
bool germanGame() {
    std::ifstream file(besideDll("config.lcl"));
    std::string word;
    int number = 0;
    while (file >> word)
        if (word == "language") file >> number;
    return number == 2;
}

static SIZE monitorSize() { return {GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)}; }

void loadSettings() {
    const std::string file = besideDll("dd_renderer.ini");
    auto number = [&](const char *section, const char *key, int fallback) {
        return static_cast<int>(GetPrivateProfileIntA(section, key, fallback, file.c_str()));
    };
    g_settings.german = germanGame();
    g_settings.viewHeight = number("display", "view_height", 768);
    if (g_settings.viewHeight < 400 || g_settings.viewHeight > 2400) g_settings.viewHeight = 768;
    g_settings.zoom = number("display", "zoom_percent", 100) / 100.0;
    g_settings.hd = number("display", "hd", 1) != 0;
    g_settings.cheats = number("display", "cheats", 0) != 0;
    g_settings.hdDetail = std::clamp(number("display", "hd_detail", 100), 0, 100) / 100.0;
    g_settings.effects = number("display", "effects", 1) != 0;
    g_settings.glow = std::clamp(number("display", "glow", 50), 0, 100) / 100.0;
    g_settings.shadowSoftness = std::clamp(number("display", "shadow_softness", 50), 0, 100) / 100.0;
    g_settings.fog = number("display", "fog", 1) != 0;
    g_settings.fogStrength = std::clamp(number("display", "fog_strength", 50), 0, 100) / 100.0;
    g_settings.water = number("display", "water", 1) != 0;
    g_settings.waterStrength = std::clamp(number("display", "water_strength", 50), 0, 100) / 100.0;
    g_settings.sparks = number("display", "sparks", 1) != 0;
    g_settings.sparksStrength = std::clamp(number("display", "sparks_strength", 50), 0, 100) / 100.0;
    g_settings.mood = number("display", "mood", 1) != 0;
    g_settings.moodStrength = std::clamp(number("display", "mood_strength", 50), 0, 100) / 100.0;
    g_settings.smoothMotion = number("display", "smooth_motion", 1) != 0;
    g_settings.relief = number("display", "relief", 1) != 0;
    g_settings.reliefStrength = std::clamp(number("display", "relief_strength", 50), 0, 100) / 100.0;
    g_settings.rain = number("display", "rain", 1) != 0;
    g_settings.rainStrength = std::clamp(number("display", "rain_strength", 50), 0, 100) / 100.0;
    g_settings.flicker = number("display", "flicker", 1) != 0;
    g_settings.lightFlicker = std::clamp(number("display", "light_flicker", 50), 0, 100) / 100.0;
    g_settings.gameSpeed = std::clamp(number("display", "game_speed", 40), 30, 50);
    g_settings.autosave = number("display", "autosave", 0) != 0;
    g_settings.autosaveMinutes = std::clamp(number("display", "autosave_minutes", kUsualMinutes), kFewestMinutes, kMostMinutes);
    g_settings.autosaveInFight = number("display", "autosave_in_fight", 0) != 0;
    g_settings.flameSpeed = std::clamp(number("display", "flame_speed", 50), 25, 100) / 100.0;
    g_settings.tradeHeight = std::clamp(number("display", "trade_height", 40), 0, 100) / 100.0;
    g_settings.tradeColumns = std::clamp(number("display", "trade_columns", 2), 1, 3);
    g_settings.longDusk = number("display", "long_dusk", 1) != 0;
    g_settings.clock = number("display", "clock", 0) != 0;
    g_settings.escCloses = number("keys", "esc_closes_windows", 1) != 0;
    g_settings.takeAllKey = std::clamp(number("keys", "take_all", VK_SPACE), 0, 254);
    auto place = [&](const char *x, const char *y) {
        return POINT{std::clamp(number("display", x, -1), -1, 10000), std::clamp(number("display", y, -1), -1, 10000)};
    };
    g_settings.settingsPlace = place("settings_x", "settings_y");
    g_settings.cheatsPlace = place("cheats_x", "cheats_y");
    g_settings.hdMemory = std::clamp(number("display", "hd_memory_mb", 1536), 64, 2560);
    char path[MAX_PATH];
    GetPrivateProfileStringA("display", "hd_path", besideDll("hd").c_str(), path, MAX_PATH, file.c_str());
    g_settings.hdPath = path;
    GetPrivateProfileStringA("debug", "capture_dir", besideDll("").c_str(), path, MAX_PATH, file.c_str());
    g_settings.captureDir = path;
    g_settings.highMemory = number("debug", "high_memory", 0) != 0;
    g_settings.hdView = number("debug", "hd_view", 0);
    g_settings.integratedGpu = number("display", "integrated_gpu", 0) != 0;
    g_settings.syncInterval = number("display", "vsync", 1) != 0;
    g_settings.captureInterval = number("debug", "capture_interval", 0);
    g_settings.testInput = number("debug", "test_input", 0) != 0;
    g_settings.windowWidth = number("display", "window_width", 0);
    g_settings.windowHeight = number("display", "window_height", 0);
    // Chosen on a larger monitor. A test may draw more than fits.
    const SIZE monitor = monitorSize();
    if (!g_settings.testInput && (g_settings.windowWidth > monitor.cx || g_settings.windowHeight > monitor.cy)) g_settings.windowWidth = g_settings.windowHeight = 0;
    DeleteFileA(besideDll("dd_renderer.log").c_str());
}

void saveSetting(const char *key, int value) {
    WritePrivateProfileStringA("display", key, std::to_string(value).c_str(), besideDll("dd_renderer.ini").c_str());
}

void saveKeySetting(const char *key, int value) {
    WritePrivateProfileStringA("keys", key, std::to_string(value).c_str(), besideDll("dd_renderer.ini").c_str());
}

void logLine(const char *format, ...) {
    FILE *f = fopen(besideDll("dd_renderer.log").c_str(), "a");
    if (!f) return;
    fprintf(f, "%10lu  ", GetTickCount());
    va_list args;
    va_start(args, format);
    vfprintf(f, format, args);
    va_end(args);
    fputc('\n', f);
    fclose(f);
}

SIZE outputSize() {
    if (g_settings.windowWidth > 0 && g_settings.windowHeight > 0)
        return {g_settings.windowWidth, g_settings.windowHeight};
    return monitorSize();
}

static SIZE pictureSize(int height, SIZE out) {
    return {(MulDiv(height, out.cx, out.cy) + 7) & ~7, height};
}

SIZE viewSize() { return pictureSize(g_settings.viewHeight, outputSize()); }

static SIZE g_wantedOutput{};   // of the next start, 0: the same as now
static SIZE wantedPicture(int height) { return pictureSize(height, g_wantedOutput.cx ? g_wantedOutput : outputSize()); }

static int percentOf(int height) { return MulDiv(kUsualHeight, 100, height); }
static int g_wantedHeight = 0;  // of the next start, 0: the same as now

int interfaceSize() { return percentOf(g_settings.viewHeight); }
int wantedInterfaceSize() { return g_wantedHeight ? percentOf(g_wantedHeight) : interfaceSize(); }

// The size of the game is in its config.div, lines "width 1232" and "height 768".
static std::string readGameFile() {
    std::ifstream in(besideDll("config.div"), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Place of the number after a key at the start of a line, npos if there is none.
static size_t numberAfter(const std::string &text, const char *key) {
    const size_t at = text.compare(0, strlen(key), key) ? text.find(std::string("\n") + key) : 0;
    return at == std::string::npos ? at : text.find(key, at) + strlen(key);
}

static SIZE gameSize() {
    const std::string text = readGameFile();
    const size_t width = numberAfter(text, "width "), height = numberAfter(text, "height ");
    if (width == std::string::npos || height == std::string::npos) return {};
    return {atoi(text.c_str() + width), atoi(text.c_str() + height)};
}

static bool writeGameSize(SIZE size) {
    std::string text = readGameFile();
    for (const auto &[key, value] : {std::pair<const char *, int>{"width ", size.cx}, {"height ", size.cy}}) {
        const size_t at = numberAfter(text, key);
        if (at == std::string::npos) return false;
        text.replace(at, text.find_first_not_of("0123456789", at) - at, std::to_string(value));
    }
    // The game does not start without this file, so it is replaced only when the new one is complete.
    const std::string name = besideDll("config.div"), part = name + ".new";
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    return out && MoveFileExA(part.c_str(), name.c_str(), MOVEFILE_REPLACE_EXISTING);
}

void setInterfaceSize(int percent) {
    percent = std::clamp((percent + 2) / 5 * 5, kSmallestInterface, kLargestInterface);
    if (percent == wantedInterfaceSize()) return;
    // The current height for the current size, which may not be a round number.
    const int height = percent == interfaceSize() ? g_settings.viewHeight : MulDiv(kUsualHeight, 100, percent) & ~1;
    if (!writeGameSize(wantedPicture(height))) {
        logLine("config.div cannot be changed, the interface keeps its size");
        return;
    }
    saveSetting("view_height", height);
    g_wantedHeight = height;
}

void prepareOriginalSettings() {
    // The game has read its size already. It may differ from ours: the game writes the old one back when its options are confirmed, and
    // another monitor needs another width. This run keeps the size of the game, the next one gets ours.
    const SIZE wanted = viewSize();
    SIZE size = gameSize();
    if (size.cx < 640 || size.cy < 400 || size.cy > 2400) size = wanted;
    if (size.cx != wanted.cx || size.cy != wanted.cy) {
        logLine("the game starts with %ldx%ld instead of %ldx%ld, right with the next start", size.cx, size.cy, wanted.cx, wanted.cy);
        g_wantedHeight = wanted.cy;
        g_settings.viewHeight = size.cy;
        keepInterfaceSize();
    }
    // The game writes this file itself, with the size it was running at. Width at 0x0c, height at 0x10.
    std::fstream file(besideDll("slashed-software.cfg"), std::ios::binary | std::ios::in | std::ios::out);
    const int32_t values[] = {size.cx, size.cy};
    if (!file.seekp(0x0c) || !file.write(reinterpret_cast<const char *>(values), sizeof values)) logLine("slashed-software.cfg cannot be changed");
}

void keepInterfaceSize() {
    if (g_wantedHeight || g_wantedOutput.cx) writeGameSize(wantedPicture(g_wantedHeight ? g_wantedHeight : g_settings.viewHeight));
}

int wantedWindow() {
    const SIZE monitor = monitorSize();
    if (g_wantedOutput.cx) return g_wantedOutput.cy == monitor.cy ? 0 : MulDiv(g_wantedOutput.cy, 100, monitor.cy);
    return g_settings.windowWidth > 0 && g_settings.windowHeight > 0 ? std::max(1, MulDiv(g_settings.windowHeight, 100, monitor.cy)) : 0;
}

void setWantedWindow(int percent) {
    if (percent == wantedWindow()) return;
    const SIZE monitor = monitorSize();
    const SIZE window{MulDiv(monitor.cx, percent, 100), MulDiv(monitor.cy, percent, 100)};
    g_wantedOutput = percent ? window : monitor;
    saveSetting("window_width", window.cx);
    saveSetting("window_height", window.cy);
}
