// The main menu and the loading screen, which show the same picture: enlarges it until it fills a wide screen while the logo keeps its size, and
// names the renderer beside the version of the game.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <cstdint>
#include <memory>
#include <vector>

struct HdImage;
struct Pixels;

void startMainMenu();   // changes the game in memory, if it is the known version

// Whether this is one of the pictures of the menu, as read from its file. A new game brings one of them as its own `shot.xxx`.
bool isMenuPicture(const Pixels &picture);

// The game submits an image of the interface, with the arguments of the container method +0x28 and the place in the game it comes from. True if
// `changed` has to take the place of the arguments. `wide` is set if the picture fills the screen, leaving nothing beside the page.
constexpr int kImageArguments = 8;
bool changeMenuImage(const uint32_t *arguments, uint32_t caller, uint32_t *changed, bool *wide);
// The enlarged picture for the HD interface, from the bottom to the top. Empty for all other images.
const std::vector<std::shared_ptr<HdImage>> &menuImages(ID3D11Device *device, uint32_t address);
void tidyMenu(bool shown);  // once per picture: gives memory back some time after the menu was closed
void forgetMenuImages();    // drops the textures, for a new device
