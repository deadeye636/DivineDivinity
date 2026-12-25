// The windows of the renderer: settings (Ctrl+Z) and cheats (Ctrl+H, only if switched on in dd_renderer.ini).
#pragma once
#include "panel_window.h"

void togglePanel();
void toggleCheatPanel();
// Shows the settings for a moment, as feedback for the mouse wheel.
void flashPanel();

// Offers a window message to the windows, before its mouse position is converted. True if the game must not see it.
bool panelMessage(UINT message, WPARAM wParam, LPARAM lParam);
// The window to show, at most one.
PanelImage panelImage(SIZE output);

PanelWindow &cheatPanel();
