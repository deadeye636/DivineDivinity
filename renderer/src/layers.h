// Zoom: draws world and interface with separate copies of the original renderer and lets the presenter combine them.
#pragma once
#include <windows.h>

// Instances of the original renderer. The main one belongs to the game and draws the interface while zoomed, on black.
// The second one repeats the interface on white; the difference of both tells how transparent it is.
enum Instance { kMain, kWhite, kWorld, kInstances };

using LoadInstance = HMODULE (*)(Instance);

// Called once the main instance is initialised. Returns false if the game version is unknown; then there is no zoom.
bool startLayers(HMODULE original, LoadInstance load);
// Wraps the sprite container for the game.
void *wrapContainer(void *container);
void beginLayers(int argument);
// Before the picture is shown.
void finishLayers();

// Where the four glow functions go at the moment: line, rectangle, square, quad.
extern void *glowTargets[4];

// The place in the world, in pixels, that is shown under a position of the picture. False without a world.
bool shownWorldPlace(POINT position, POINT *place);

// Provided by the plugin: the mouse in pixels of the picture.
void mousePosition(POINT *p);

void setZoom(double zoom);
double currentZoom();
bool zoomAvailable();
void changeZoom(int steps);

// Pixels of the surface an instance draws to, null while it has none.
struct SurfaceView { WORD *pixels; int width, height; };
SurfaceView surfaceOf(int instance);
void setSurfaceOf(int instance, SurfaceView surface);
