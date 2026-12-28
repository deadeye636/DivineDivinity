// The pages of the journal and the bar below the map on wide screens: puts new stone behind them that reaches both edges of the screen. The
// parchment and the buttons stay those of the game.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <cstdint>
#include <memory>
#include <vector>

struct HdImage;

// Like changeMenuImage in main_menu.h.
bool changeJournalImage(const uint32_t *arguments, uint32_t caller, uint32_t *changed, bool *wide);
// The bar of the map reaches the renderer as part of a window, see window_parts.h. Every sprite the game draws into a window comes by here.
void noteJournalBar(uint32_t pixels, uint32_t sprite);
// If an image is the new picture for such a window: the window of the game, where it begins in the new picture, and the sprite of its old stone.
struct JournalWindow { uint32_t image = 0, bar = 0; int x = 0; };
JournalWindow journalWindow(uint32_t address);
// The new picture for the HD interface, from the bottom to the top. Empty for all other images.
const std::vector<std::shared_ptr<HdImage>> &journalImages(ID3D11Device *device, uint32_t address);
void tidyJournal(bool shown);   // once per picture: gives memory back some time after the journal was closed
void forgetJournalImages();     // drops the textures, for a new device
