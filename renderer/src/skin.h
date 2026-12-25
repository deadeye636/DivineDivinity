// Pictures and letters of the game for our own windows. The pictures come from the HD packs, the letters from the fonts of the installed
// game; nothing of it is part of this project.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <cstdint>
#include <vector>

// Colours multiplied by their opacity, blue in the lowest byte like in a bitmap of Windows.
struct SkinImage {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;
};

// Image numbers in bank 8.
enum SkinPart { kSkinWindow = 186, kSkinButton = 392, kSkinButtonHot = 393, kSkinGroove = 500, kSkinCloseHot = 243,
                kSkinCursor = 139 };
enum SkinFont { kFontText, kFontTitle, kFontQuiet, kFontButton };

// Whether everything is there. Only while pictures are shown.
void startSkin(ID3D11Device *device, ID3D11DeviceContext *context);
void stopSkin();
bool skinAvailable();
// An image enlarged by `scale`, null if it is missing. Changes render targets, shaders and blending. Stays valid until the next call.
const SkinImage *skinImage(SkinPart part, double scale);

// A picture to draw into, first row on top.
struct Canvas { uint32_t *pixels; int width, height; };
// Part of an image without scaling.
void drawSkin(const Canvas &to, const SkinImage &image, const RECT &from, int x, int y);
// The left and right end of an image, and its middle repeated in between, `width` pixels in all.
void drawSkinWide(const Canvas &to, const SkinImage &image, int x, int y, int width);
// The frame of a window with its ornaments, for any size. False if it could not be loaded.
bool drawSkinWindow(const Canvas &to, double scale);
// One line, in the middle of the height of `place`. `size` is the height of the letters in pixels. Text that is too long becomes smaller.
void drawSkinText(const Canvas &to, SkinFont font, const wchar_t *text, const RECT &place, double size, UINT align);
