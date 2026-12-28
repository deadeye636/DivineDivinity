// Makes the window for trading taller, so that its lists show more things. Repair and identify use the same window.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <cstdint>
#include <memory>
#include <vector>

struct HdImage;

void startTradeWindow();    // changes the game in memory, if it is the known version
bool tradeWindowAvailable();
// The game submits an image of the interface, see changeMenuImage in main_menu.h. Changes the pictures that cover lists during repair and identify.
bool changeTradeCover(const uint32_t *arguments, uint32_t *changed);
// The taller pictures for the HD interface. Empty for all other images.
const std::vector<std::shared_ptr<HdImage>> &tradeImages(ID3D11Device *device, uint32_t address);
void tidyTradeWindow();     // once per picture: gives memory back some time after the window was closed
void forgetTradeImages();   // drops the textures, for a new device
