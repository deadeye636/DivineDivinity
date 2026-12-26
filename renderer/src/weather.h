// The rain of the game: how much falls, where it reaches the ground, and the drops of the original.
#pragma once

enum Weather { kFromGame, kRain, kStorm, kWeathers };

void startWeather();            // checks whether this is the known version of the game
bool rainAvailable();
double rainAmount();            // 0 none, 1 as much as the game knows
bool heroIndoors();             // the roof above the hero is not drawn
bool isIndoors(int x, int y);   // a place in the world, in pixels
void hideOriginalRain(bool hidden);
// Cheat: rain or storm all the time. Forgotten when the game ends, and never part of a saved game.
Weather forcedWeather();
void forceWeather(Weather weather);
