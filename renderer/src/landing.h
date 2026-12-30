// Finds a place where the hero can stand, for a teleport to a place that is only pointed at.
#pragma once
#include <windows.h>

// Takes the free cell that is shown nearest to a place in the world, in pixels. False if there is none close by. `cell` counts in units of 32 pixels.
// The black outside of rooms is no floor, unless the hero stands on it already: a few rooms consist of things on black tiles.
bool findLanding(POINT place, bool onBlack, POINT *cell);
