// Puts the renderer into the installed game or into a copy of it, and takes it out again. No windows in here except the progress of copying.
#pragma once
#include <filesystem>
#include <string>

struct Request {
    std::filesystem::path game;     // installed by GOG
    std::filesystem::path target;   // the same folder, or that of a copy; one that has the renderer already gets the new version
    std::filesystem::path packs;    // folder with the HD packs, may be empty
    bool copy = false;              // the installed game must stay as it is
    bool quests = true;             // the quest fixes of the patch from 2003
    bool repairs = true;            // our own on top of them; nothing without them
    bool shortcut = false;          // on the desktop
    bool quiet = false;             // no progress window
};

enum class GameState { kMissing, kUnknownVersion, kGood };

bool german();
inline const wchar_t *tr(const wchar_t *english, const wchar_t *germanText) { return german() ? germanText : english; }

std::filesystem::path findGame();                               // empty if there is none
std::filesystem::path usualTarget();
GameState checkGame(const std::filesystem::path &folder);
bool isOurs(const std::filesystem::path &folder);               // has our renderer
bool isInstalled(const std::filesystem::path &folder);         // it was put into the game itself, so it can be removed
// Whether the player wanted the quest fixes and our own repairs the last time; yes if never asked.
bool wantsQuests(const std::filesystem::path &folder);
bool wantsRepairs(const std::filesystem::path &folder);
// Whether they can be put in or are in: another version, for example of a mod, is left alone.
bool knownQuests(const std::filesystem::path &folder);
// What is wrong with the request, empty if nothing.
std::wstring problem(const Request &request);
// Empty if all went well, else what went wrong.
std::wstring install(const Request &request);
// Puts the game back as it was. Saved games stay.
std::wstring removeFrom(const std::filesystem::path &game);
