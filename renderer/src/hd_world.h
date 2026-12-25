// Draws the world with the HD textures. Light, shadows and effects are not calculated again but taken from the picture of the
// original renderer, see renderer/README.md.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <cstdint>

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

// Notes what the original renderer has just drawn. `container` is its CSpriteContainer. The images are read here, because the
// game may free them later.
// `camera` is the place of its first pixel in the world.
void recordScene(const uint8_t *container, POINT camera);
void dropScene();
// Once per picture, also while HD is off: gives memory back.
void tidyHdWorld();

// Where world pixels go: output pixel = world pixel * scale + offset.
struct WorldPlacement { float scale, left, top; };
// `original` is the world picture of the original renderer. Changes render targets, shaders and blending. Returns
// the finished world in the size of the output, or null if there is nothing to draw.
ID3D11ShaderResourceView *drawHdWorld(ID3D11DeviceContext *context, ID3D11ShaderResourceView *original, SIZE world, SIZE output,
                                      const WorldPlacement &placement);
