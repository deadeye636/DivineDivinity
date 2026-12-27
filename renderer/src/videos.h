// The videos of the game: takes them over from the Bink library before they reach the picture of the game, so that they can have any size.
#pragma once
#include <cstdint>

// The brightness of every pixel, then red and blue difference with half the width and height (YV12, BT.601, 16 to 235).
struct VideoPicture {
    const uint8_t *pixels = nullptr;
    int width = 0, height = 0;
};

void startVideos();             // changes the game in memory, if it is the known version
VideoPicture takeVideo();       // what the game has drawn since the last call; without pixels if that was no video
