// The dusk: how long it takes, storms during it, and the light of lamps, which the original calculates wrongly: it jumped at midnight and at 5 o'clock.
#pragma once
#include <windows.h>

// Corrects the calculation in one copy of the original renderer. Leaves it alone if the code looks different than expected.
void correctDuskLight(HMODULE renderer);

// The light of the time of day goes through here. It gets dark from 21 to 24 o'clock and light from 5 to 8 with `Settings::longDusk`, else
// from 23 to 24 and from 5 to 6 as in the original. There always is a dusk; the original leaves it out in some sessions.
void startDusk();
bool duskAdjustable();
