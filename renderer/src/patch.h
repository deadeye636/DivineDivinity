// Changes to the code of the running game.
#pragma once
#include <cstdint>

// Whether there is a call at the address and leads where we expect. Safe with an unknown game version.
bool callMatches(uintptr_t site, uintptr_t expected);
bool redirectCall(uintptr_t site, uintptr_t expected, void *target);
// The same for a jump with which a function ends.
bool jumpMatches(uintptr_t site, uintptr_t expected);
bool redirectJump(uintptr_t site, uintptr_t expected, void *target);
// Replaces the start of a function by a jump, if it still consists of the expected bytes (at least five, whole instructions).
bool replaceStart(uintptr_t function, const uint8_t *expected, int size, void *target);
// Overwrites bytes in the code, for example the operand of an instruction.
bool writeCode(uintptr_t address, const void *bytes, int size);
// Replaces a pointer, for example in a table of methods.
bool replaceSlot(uintptr_t slot, void *target);
