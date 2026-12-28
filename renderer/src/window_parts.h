// Some windows are drawn by the game into a buffer of their own and reach the renderer as one picture. This notes what goes in.
#pragma once
#include <windows.h>
#include <cstdint>
#include <vector>

// Return addresses of the calls that submit such a picture: for all windows, and for the four lists of the trade window.
constexpr uint32_t kShowsWindow = 0x51aa80, kShowsList[] = {0x531d58, 0x531ebe, 0x53202a, 0x532196};

struct WindowPart {
    uint32_t image, caller;     // image in the memory of the game, return address of the call that drew it
    int x, y;                   // in the buffer
    RECT clip;                  // nothing outside was drawn
};

void startWindowParts();
void forgetWindowParts();       // at the start of a picture
// What was drawn into the buffer behind an image since then, in the same order.
void windowParts(uint32_t image, std::vector<WindowPart> *parts);
