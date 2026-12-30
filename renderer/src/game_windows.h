// Two shortcuts for the windows of the game, and its headings in the right place at other sizes of the interface. ESC closes the topmost one, a key takes everything out of an open container.
// Also tells where our own signs would cover a window, and keeps the display mode when the game becomes active again.
#pragma once
#include <windows.h>

void startGameWindows();        // checks whether this is the known version of the game
// Offers a key message. True if the game must not see it.
bool gameWindowMessage(UINT message, WPARAM wParam, LPARAM lParam);
// Whether the bar of the game shows, so neither a page, a conversation nor a scene, and no window of the game reaches into this part of its picture.
bool freePlace(const RECT &place);
// Whether a window of the game or its bar lies under a position of the picture.
bool underWindow(POINT position);
// Neither menu, map, conversation, trade nor a question on top.
bool normalGame();
