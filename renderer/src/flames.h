// Slows down the pictures of fires, candles and lamps. The original shows a new one with every tick of the game.
#pragma once

void startFlames();             // changes the game in memory, if it is the known version
bool flamesAvailable();
double flameSpeed();            // 1 as in the original
void setFlameSpeed(double speed);
