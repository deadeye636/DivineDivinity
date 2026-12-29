// Draws the world with the HD textures. Light, shadows and effects are not calculated again but taken from the picture of the
// original renderer, see renderer/README.md.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <cstdint>
#include <memory>
#include <vector>

struct HdImage;

bool startHdWorld(ID3D11Device *device);
void stopHdWorld();

// Player settings
bool hdAvailable();
bool hdEnabled();           // chosen by the player and possible
void setHdEnabled(bool enabled);
double hdDetail();          // 0 soft original, 1 full HD
void setHdDetail(double detail);
bool effectsEnabled();      // chosen by the player; they show only while HD is on
void setEffectsEnabled(bool enabled);
double glowStrength();      // 0 none, 1 strong
void setGlowStrength(double strength);
double shadowSoftness();    // 0 hard as in the original, 1 very soft
void setShadowSoftness(double softness);
double lightFlicker();      // 0 steady as in the original, 1 strong
void setLightFlicker(double strength);
bool lightFlickers();       // switched on and not zero
bool sparksFly();

// Decides who draws the rain, and looks for water. `world`: size of the picture of the world.
void followTiles(POINT camera, SIZE world);
// Takes the fog out of the original renderer before it draws, if we draw our own.
void takeFog(uint8_t *container);

// Lightning and magic fire are lines of light. With HD our renderer draws them, sharp at every zoom. Between these two the lines have a
// place among the sprites of this list, later ones lie on top.
void takeLines(const uint8_t *container);
void endLines();
// A line the game draws, with the arguments of DllSlashedGlowDrawLine: both ends, colour, width at both (the original uses the second
// one), target. True if our renderer draws it; false if it is up to the original.
bool __cdecl takeGlowLine(int *arguments);
// Has the original draw the lines of this picture after all, on top of everything, for a screenshot.
void drawTakenLines(void *original, uint32_t target);
// From now on lines belong to the world and go into this video memory. The game hands over that of the interface for some. 0 ends it.
void linesInWorld(uint32_t target);

// Notes what the original renderer has just drawn. `container` is its CSpriteContainer. The images are read here, because the
// game may free them later.
// `camera` is the place of its first pixel in the world.
void recordScene(const uint8_t *container, POINT camera);
void dropScene();
// The same for the interface and the menus. First every image, with the arguments of the container method +0x28 (image, x, y,
// depth, flags) and the place in the game it comes from, then recordInterface when they are drawn.
// `picture` is the size of the picture they are drawn into.
void noteInterface(const uint32_t *arguments, uint32_t caller);
void recordInterface(SIZE picture);
void dropInterface();
// Once per picture, also while HD is off: gives memory back.
void tidyHdWorld();

// Where world pixels go: output pixel = world pixel * scale + offset.
struct WorldPlacement { float scale, left, top; };
// `original` is the world picture of the original renderer. Changes render targets, shaders and blending. Returns
// the finished world in the size of the output, or null if there is nothing to draw.
ID3D11ShaderResourceView *drawHdWorld(ID3D11DeviceContext *context, ID3D11ShaderResourceView *original, SIZE world, SIZE output,
                                      const WorldPlacement &placement);
// Draws one HD image enlarged by `scale` and reads the result back: colours multiplied by their opacity, blue in the lowest byte. Changes
// render targets, shaders and blending.
bool renderImage(ID3D11DeviceContext *context, const std::shared_ptr<HdImage> &image, SIZE size, double scale, std::vector<uint32_t> *pixels);
// The interface with its HD images, in the size of the output, colours multiplied by their opacity. `original` is the interface of
// the original renderer in the same form. Null if there is nothing to improve.
ID3D11ShaderResourceView *drawHdInterface(ID3D11DeviceContext *context, ID3D11ShaderResourceView *original, SIZE size, SIZE output,
                                          const WorldPlacement &placement);
