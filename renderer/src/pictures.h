// What the pictures we put in the place of those of the game have in common: files built into the DLL, masks, and both formats, for the game and in HD.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct HdImage;

struct Colour { float r = 0, g = 0, b = 0; };
struct Pixels {
    std::vector<uint32_t> data;             // red in the lowest byte
    int width = 0, height = 0;
    uint32_t at(int x, int y) const { return data[size_t(y) * width + x]; }
};

inline Colour colourOf(uint32_t p) { return {float(p & 255), float(p >> 8 & 255), float(p >> 16 & 255)}; }
inline Colour mixed(Colour a, Colour b, float part) { return {a.r + (b.r - a.r) * part, a.g + (b.g - a.g) * part, a.b + (b.b - a.b) * part}; }

// A picture built into the DLL. False if it does not have this size. Needs COM.
bool readResource(int number, int width, int height, Pixels *to);
// A picture of the game: TGA, 24 bits without compression. False if the file is missing or broken.
bool readTga(const std::string &file, Pixels *to);
// The value of a mask between its pixels, 0 to 1. Nothing outside.
float maskAt(const Pixels &masks, int channel, double x, double y);
// The pixels of a row of a sprite of the game, null if it has holes.
const uint16_t *spriteRow(const uint8_t *image, int y, int width);
// A sum over every eighth pixel in every eighth row, to recognise a picture. 0 if it has holes. The same as in tools/textures/journal.py.
uint64_t spriteSum(const uint8_t *image, int width, int height);
// A sprite of the game without holes. It points to `colours`, and the first bytes are taken from another one. The sprite holds size and per row:
// number of runs, address of the pixels, start and length of the only run, two more bytes.
std::vector<uint8_t> buildSprite(const std::vector<uint16_t> &colours, int width, int height, const uint8_t *like);
constexpr int kMips = 3;
Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> textureOf(ID3D11Device *device, const Pixels &pixels, int mips);
// Part of an image from the HD packs, enlarged by `scale`. It begins at `left` and `top` of the original and has `width` times `height` pixels.
bool renderPack(ID3D11Device *device, const HdImage &whole, int left, int top, int width, int height, double scale, Pixels *to);
// One layer of such a picture: its enlargement and place in the picture.
std::shared_ptr<HdImage> layer(Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> hd, int width, int height, double enlarged, double x, double y);
