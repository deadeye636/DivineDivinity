// Enlarges the texts of the game without a model. The upscaling models make small letters lumpy.
#pragma once
#include <cstdint>
#include <vector>

constexpr int kTextScale = 4, kTextMargin = 1;  // margin in pixels of the game, for the soft outline

// `pixels` as RGBA, hidden ones are zero. The result has kTextScale pixels for each one and kTextMargin around it, its colours are
// multiplied by their opacity.
std::vector<uint32_t> smoothText(const std::vector<uint32_t> &pixels, int width, int height);
