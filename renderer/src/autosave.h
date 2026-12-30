// Saves the game by itself every few minutes, into three places of its own that take turns.
#pragma once

void startAutosave();       // changes the game in memory, if it is the known version
bool autosaveAvailable();
bool autosaveFailed();      // the last time
constexpr int kFewestMinutes = 1, kMostMinutes = 999, kUsualMinutes = 10;
