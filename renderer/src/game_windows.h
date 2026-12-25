// Two shortcuts for the windows of the game, and its headings in the right place at other sizes of the interface. ESC closes the topmost one, a key takes everything out of an open container.
// Also keeps the display mode when the game becomes active again.
#pragma once
#include <windows.h>

void startGameWindows();        // checks whether this is the known version of the game
// Offers a key message. True if the game must not see it.
bool gameWindowMessage(UINT message, WPARAM wParam, LPARAM lParam);
