// Images of the game as textures: the original pixels, and the HD version from the packs once it is loaded.
// File format of the packs: docs/hd-pack-format.md
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

constexpr int kFigureLayers = 5;

// One layer of a figure in HD, at its place in the figure.
struct HdLayer {
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> texture;
    int left = 0, top = 0;                                      // world pixels
};

struct HdImage {
    int width = 0, height = 0;                                  // of the original, in world pixels
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> original;  // hidden pixels are zero
    // Set by the loading thread, for short texts at once; valid once `ready` is true.
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> hd;
    int left = 0, top = 0, hdWidth = 0, hdHeight = 0;           // place in the original in world pixels, size in texels
    float enlarged = 1, shiftX = 0, shiftY = 0;                 // for our own pictures, see pictures.h: shows it larger and at another place
    std::atomic<bool> ready{false};
    // Figures: the loading thread sets the layers, bottom one first. The drawing thread stacks them into `hd`, whose colours are
    // then multiplied by their opacity, and calls finishFigure.
    std::vector<HdLayer> layers;
    std::atomic<bool> layersReady{false};
    bool figure = false;                                        // colours multiplied by their opacity: figures and texts
    int lastUsed = 0;
};

// Reads the tables of all packs. Returns false if there are none.
bool openPacks();
bool packsAvailable();

// Look up images at the addresses the game draws them from. Null if the memory holds no valid image. Game thread only.
std::shared_ptr<HdImage> spriteImage(ID3D11Device *device, uint32_t address);
// A text of the interface, null for pictures without holes. The game builds these images anew all the time, so they are found by their content.
std::shared_ptr<HdImage> textImage(ID3D11Device *device, uint32_t address);
// Takes the place of the function at 0x559340, which cuts an image to the shape of a second one. Calls it and notes the image.
void __cdecl cutImage(uint32_t image, uint32_t shape, uint32_t *result, int *size, int dx, int dy, uint32_t flags, uint32_t mode);
// The image a result was cut from and the part of it that is left. Null for all others.
std::shared_ptr<HdImage> uncutImage(ID3D11Device *device, uint32_t address, RECT *rest);
std::shared_ptr<HdImage> floorImage(ID3D11Device *device, uint32_t base, uint32_t overlay);
// An image of the interface (banks 8 and 12) by its number, loaded at once and not kept. Without `original`.
bool hasPackImage(int bank, int index);
std::shared_ptr<HdImage> packImage(ID3D11Device *device, int bank, int index);
void finishFigure(HdImage &image, ID3D11ShaderResourceView *stacked);
// Takes the place of the function at 0x557dd0, with which the game stacks the layers of a figure into one image. Calls it and
// notes the layers.
void *__fastcall stackLayers(void *self, void *, const uint32_t *layers, const int *x, const int *y, int count, int *left, int *top);
// Takes the place of the function at 0x4903a0, which applies effects to an image, such as the red tint under the mouse, and
// returns a changed copy or null. Calls it and notes which image the copy was made from.
uint32_t __fastcall applyEffects(void *self, void *, uint32_t image, uint32_t a, uint32_t b, uint32_t c, uint32_t d);
// Once per picture: drops what was not used for longest when the limit is exceeded, texts and images without HD soon after their last use, and
// while HD is off everything after a while.
void trimImages(bool enabled);
// Drops everything, for a new device.
void forgetImages();
