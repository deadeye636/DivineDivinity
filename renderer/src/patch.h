// Changes to the code of the running game.
#pragma once
#include <cstdint>

// Whether there is a call at the address and leads where we expect. Safe with an unknown game version.
bool callMatches(uintptr_t site, uintptr_t expected);
bool redirectCall(uintptr_t site, uintptr_t expected, void *target);
// Replaces a pointer, for example in a table of methods.
bool replaceSlot(uintptr_t slot, void *target);
