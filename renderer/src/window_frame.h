// The window of the game on the desktop: its frame, its place, the pointer on the frame, and closing it.
// Full screen, and a window that would not fit with a frame, have none of this.
#pragma once
#include <windows.h>

// Gives the new, still hidden window its frame and place.
void frameWindow(HWND window);
// The original sizes the window like its picture; it has to keep covering the output.
bool keepWindowSize(HWND window, bool repaint);
// Offers a window message. True if the game must not see it, the answer is in `result` then.
bool frameMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam, LRESULT *result);
