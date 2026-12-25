#include "settings.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <fstream>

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
    g_settings.flameSpeed = std::clamp(number("display", "flame_speed", 50), 25, 100) / 100.0;
    g_settings.escCloses = number("keys", "esc_closes_windows", 1) != 0;
    g_settings.takeAllKey = std::clamp(number("keys", "take_all", VK_SPACE), 0, 254);
    g_settings.hdMemory = std::clamp(number("display", "hd_memory_mb", 1536), 64, 2560);
    char path[MAX_PATH];
    GetPrivateProfileStringA("display", "hd_path", besideDll("hd").c_str(), path, MAX_PATH, file.c_str());
    g_settings.hdPath = path;
    g_settings.highMemory = number("debug", "high_memory", 0) != 0;
    g_settings.hdView = number("debug", "hd_view", 0);
    g_settings.windowWidth = number("display", "window_width", 0);
    g_settings.windowHeight = number("display", "window_height", 0);
    g_settings.integratedGpu = number("display", "integrated_gpu", 0) != 0;
    g_settings.syncInterval = number("display", "vsync", 1) != 0;
    g_settings.captureInterval = number("debug", "capture_interval", 0);
    g_settings.testInput = number("debug", "test_input", 0) != 0;
    DeleteFileA(besideDll("dd_renderer.log").c_str());
}

void saveSetting(const char *key, int value) {
    WritePrivateProfileStringA("display", key, std::to_string(value).c_str(), besideDll("dd_renderer.ini").c_str());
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
    return {GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
}

SIZE viewSize() {
    const SIZE out = outputSize();
    const int width = MulDiv(g_settings.viewHeight, out.cx, out.cy);
    return {(width + 7) & ~7, g_settings.viewHeight};
}
