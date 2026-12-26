// Slows down the pictures of fires, candles and lamps. The original shows a new one with every tick of the game.
#pragma once
#include <cstdint>
#include <unordered_map>

void startFlames();             // changes the game in memory, if it is the known version
bool flamesAvailable();
unsigned gameTicks();           // since the start
enum class Shines : uint8_t { kNot, kSteady, kTorch, kFire };    // kSteady also stands for candles and lanterns
// Images of the objects in the picture the game has just drawn, by address, and what light they give. Spells and figures are
// not among them.
void collectObjects(std::unordered_map<uint32_t, Shines> *images);
double flameSpeed();            // 1 as in the original
void setFlameSpeed(double speed);
