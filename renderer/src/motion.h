// The game moves everything in ticks, 30 to 40 per second, and draws the same world again in between. This finds out what has moved with
// the last tick, so that the pictures in between can show the way there.
#pragma once
#include <vector>
#include <windows.h>

struct Mover {
    int x, y;           // where a figure stands in the world, in pixels
    float backX, backY; // the way back to where it stood one tick earlier, 0 if it stands
};

void startMotion();
// Once per picture of the world. `ticks` counts the ticks of the game, `camera` is the place of the picture in the world.
void followMotion(unsigned ticks, POINT camera);
// Once per picture shown: how much of the last step is still to be shown, from 1 right after a tick to 0. Always 0 if there are hardly more pictures than ticks:
// then it would only cost time.
float motionLeft();
POINT cameraBack();     // the way back of the camera
const std::vector<Mover> &movers();   // all figures nearby
