// The windows of the renderer: settings (Ctrl+Z) and cheats (Ctrl+H, only if switched on in dd_renderer.ini).
#pragma once
#include "panel_window.h"

void togglePanel();
void toggleCheatPanel();
// Whether one of the two is open and covers a position of the picture of the game.
bool underPanel(POINT position);
// Shows the zoom for a moment, as feedback for the mouse wheel. Not while one of the windows is open.
void showZoom();

// Offers a window message to the windows, before its mouse position is converted. True if the game must not see it.
bool panelMessage(UINT message, WPARAM wParam, LPARAM lParam);
// The window to show, at most one.
PanelImage panelImage(SIZE output);

// The sign with the time of day, shown in addition. Only for a picture with the world.
PanelImage clockImage(SIZE output);

PanelWindow &cheatPanel();
