// Changes values of the player figure in the running game. Off unless dd_renderer.ini says cheats=1.
#pragma once
#include <windows.h>
#include <string>
#include <vector>

enum Pool { kHealth, kMana, kStamina, kPools };
enum Attribute { kStrength, kDexterity, kIntelligence, kConstitution, kAttributes };

struct HeroState {
    int level = 0;                  // 0: no game loaded or the figure is dead
    int pool[kPools]{}, poolMax[kPools]{};
    int attribute[kAttributes]{};   // without equipment and spells
    int effective[kAttributes]{};   // with them
    int points = 0;                 // for attributes, not distributed yet
};

// Called once the game version is known to be the supported one.
void startCheats();
bool cheatsAvailable();

HeroState heroState();
// A frozen pool never falls, but may still rise.
bool isFrozen(Pool pool);
void setFrozen(Pool pool, bool frozen);
// Whether there is a limit to what the hero can carry. Without one the weight itself stays as it is.
bool weightLimited();
void setWeightLimit(bool on);
// These happen before the next picture of the world. Without one for a while, as on the map, they are dropped.
void changeAttribute(Attribute attribute, int by);
void levelUp();
void changePoints(int by);          // for attributes

// Whether equipment loses durability in a fight.
bool wearsOut();
void setWear(bool on);

struct Place {
    std::string name;
    int map = 0, x = 0, y = 0;  // world pixels
};
// Named places of the game whose name contains the text, in alphabetical order.
std::vector<const Place *> findPlaces(const std::string &part);
void teleport(const Place &place);
// To the place shown under a position of the picture, or the nearest one where the hero can stand. Nothing happens over a window or the bar.
void teleportTo(POINT position);

struct Item {
    std::string name;           // in the language of the game
    int kind = 0;               // number in its catalogue of objects
};
// Things the player can carry, like findPlaces. Empty until the game has loaded its data.
std::vector<const Item *> findItems(const std::string &part);
void giveItem(const Item &item);
void giveGold(int amount);
// Kind of the last thing that arrived in the inventory since the last call, else -1.
int takeGiven();

// Makes places of the current map known, as if the player had been there: all of them, or those around the figure.
void reveal(bool wholeMap);

// Carries out teleport, gifts, changes of skills and discoveries. Another map may get loaded, so this must not happen in the middle of a picture.
void finishRequests();

// Once per picture of the world, on the thread of the game.
void updateCheats();
