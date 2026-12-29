// Shows the 16-bit picture of the game in a window with Direct3D 11.
#pragma once
#include <windows.h>

bool startPresenter(HWND window);
void stopPresenter();
// pixels are RGB565, pitch in bytes
void presentPicture(const void *pixels, int width, int height, int pitch);
// Shows the last picture once more, with everything that moves by itself at its new place. Waits up to `patience` ms for the monitor.
// False if there was nothing to show, or no time.
bool presentAgain(int patience);

// The zoomed world below the next pictures. The picture itself then holds the interface on black, white the same on white.
struct WorldLayer {
    const WORD *pixels = nullptr, *white = nullptr;
    int width = 0, height = 0;
    int left = 0, top = 0;      // position of its first pixel in the picture at zoom 1
    double zoom = 1;
};
void setWorldLayer(const WorldLayer &layer);
// The next pictures show a page that covers the screen, such as a menu, the journal or the map. It fills the output at every size of the
// interface, and what is left beside it shows the page once more, soft and dark. `wide`: it fills the whole picture, nothing is left.
void setFullPage(bool page, bool wide);
// Such pages come in three sizes, and the game takes the largest one that fits.
SIZE pageSize(SIZE view);
// The part of the picture of the game that is visible while it shows such a page.
RECT shownOfPage();

// 256 values from 0 to 65535 per channel
void setGammaRamp(const WORD *red, const WORD *green, const WORD *blue);
// Saves the next picture as dd_capture_<n>.bmp in the folder capture_dir.
void requestCapture();
// Number of pictures shown so far
int presentedFrames();

// Converts a position in the client area of the window to a pixel of the game's picture.
POINT outputToPicture(POINT p);
