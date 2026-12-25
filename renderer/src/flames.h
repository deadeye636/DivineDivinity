// Slows down the pictures of fires, candles and lamps. The original shows a new one with every tick of the game.
#pragma once
#include <cstdint>
#include <unordered_map>

void startFlames();             // changes the game in memory, if it is the known version
bool flamesAvailable();
// Images of the objects in the picture the game has just drawn, by address, and whether they give light. Spells and figures are
// not among them.
void collectObjects(std::unordered_map<uint32_t, bool> *images);
double flameSpeed();            // 1 as in the original
void setFlameSpeed(double speed);
