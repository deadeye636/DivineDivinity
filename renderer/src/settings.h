// Settings from dd_renderer.ini next to the DLL, and the log file dd_renderer.log.
#pragma once
#include <windows.h>
#include <string>

struct Settings {
    bool german = false;        // language of the game, from its config.lcl
    int viewHeight = 768;       // of the picture of the game, 768 as usual; more makes the interface smaller. The world keeps its size, see layers.cpp
    double zoom = 1.0;          // factor of the player on the view, 0.5 to 2
    bool hd = true;             // use the HD packs where they have a picture
    bool cheats = false;        // allow the cheat window
    double hdDetail = 1.0;      // 0 soft original, 1 full HD
    bool effects = true;        // modern effects on top of the HD world
    double glow = 0.5;          // strength of the light around fire and magic, 0 to 1
    double shadowSoftness = 0.5; // of the edges of shadows, 0 as in the original
    bool flicker = true;         // the light around lamps and fires moves
    double lightFlicker = 0.5;   // of the light around lamps and fires, 0 steady as in the original
    bool fog = true;            // our own fog and rain instead of those of the original
    double fogStrength = 0.5;
    bool water = true;          // ponds move
    double waterStrength = 0.5;
    bool sparks = true;         // over fires and torches
    double sparksStrength = 0.5;
    bool mood = true;           // colours of the time of day
    double moodStrength = 0.5;
    bool smoothMotion = true;   // shows the way between two ticks of the game
    bool relief = true;         // lamps light the side that faces them
    double reliefStrength = 0.5;
    bool rain = true;
    double rainStrength = 0.5;
    int gameSpeed = 40;         // ticks per second
    bool autosave = false;      // saves by itself
    int autosaveMinutes = 10;   // of play in between
    bool autosaveInFight = false;
    double flameSpeed = 0.5;    // of the pictures of fires and lamps, 1 as in the original
    double tradeHeight = 0.4;   // of the window for trading: 0 as in the original, 1 as tall as the picture
    int tradeColumns = 2;       // how many things the outer lists of that window show side by side, 1 to 3
    bool longDusk = true;       // evening and morning take three hours of the game instead of one
    bool clock = false;         // a sign with the time of day in the game
    bool escCloses = true;      // ESC closes the topmost window of the game before it opens the menu
    int takeAllKey = VK_SPACE;  // virtual key that empties an open container, 0 for none
    // Where the player has put our own windows, in 1/10000 of the free room. -1: the usual place.
    POINT settingsPlace{-1, -1}, cheatsPlace{-1, -1};
    int hdMemory = 1536;        // MB for the images of the world, original and HD; at most 512 if the game has only 2 GB of addresses
    std::string hdPath;         // folder with the packs
    int windowWidth = 0;        // of the picture without the frame. 0: the whole monitor
    int windowHeight = 0;
    bool integratedGpu = false; // draw on the power-saving GPU, for example while the other one is busy
    int syncInterval = 1;       // 1 waits for the monitor, 0 does not
    int hdView = 0;             // shows a step of the HD drawing: 1 without light, 2 light, 3 additions, 4 interface parts without HD
    bool highMemory = false;    // blocks the free addresses below 2 GB, to test that the game copes with those above
    int captureInterval = 0;    // frames between two captures of the output, 0 = off
    std::string captureDir;     // folder for them
    bool testInput = false;     // accept cursor positions from a test script and keep running without focus
};

extern Settings g_settings;
extern HMODULE g_self;

std::string besideDll(const char *name);
void loadSettings();
void saveSetting(const char *key, int value);   // of the player, in [display]
void saveKeySetting(const char *key, int value);    // in [keys]
void logLine(const char *format, ...);

// Size of the interface in percent. The game takes a new one over with its next start, until then wantedInterfaceSize differs.
constexpr int kUsualHeight = 768, kSmallestInterface = 60, kLargestInterface = 125;
int interfaceSize();
int wantedInterfaceSize();
void setInterfaceSize(int percent);
// The window of the next start in percent of the monitor, 0 for full screen.
constexpr int kSmallestWindow = 50, kLargestWindow = 85;   // with frame and taskbar more does not fit
int wantedWindow();
void setWantedWindow(int percent);
// Writes a changed size again, because the game may have overwritten it. Before the game ends.
void keepInterfaceSize();
// Brings the settings of the original renderer in line, before it reads them.
void prepareOriginalSettings();

// Size of the output: the configured window or the primary monitor.
SIZE outputSize();
// Size of the picture the game renders. The width is rounded up to a multiple of 8, the surplus is cropped.
SIZE viewSize();
