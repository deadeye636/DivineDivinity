// The light of lamps and of the hero during the dusk, which the original calculates wrongly: it jumped at midnight and at 5 o'clock.
#pragma once
#include <windows.h>

// Corrects the calculation in one copy of the original renderer. Leaves it alone if the code looks different than expected.
void correctDuskLight(HMODULE renderer);
