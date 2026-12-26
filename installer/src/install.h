// Puts the renderer into a copy of the game. No windows in here except the progress of copying.
#pragma once
#include <filesystem>
#include <string>

struct Request {
    std::filesystem::path game;     // installed by GOG, never changed
    std::filesystem::path target;   // the copy; may be one of ours already, then it gets the new version
    std::filesystem::path packs;    // folder with the HD packs, may be empty
    bool shortcut = true;           // on the desktop
    bool quiet = false;             // no progress window
};

enum class GameState { kMissing, kUnknownVersion, kGood };

bool german();
inline const wchar_t *tr(const wchar_t *english, const wchar_t *germanText) { return german() ? germanText : english; }

std::filesystem::path findGame();                               // empty if there is none
std::filesystem::path usualTarget();
GameState checkGame(const std::filesystem::path &folder);
bool isOurs(const std::filesystem::path &folder);               // a copy this program has made
// What is wrong with the request, empty if nothing.
std::wstring problem(const Request &request);
// Empty if all went well, else what went wrong.
std::wstring install(const Request &request);
