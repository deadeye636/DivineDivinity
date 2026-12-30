#include "cheats.h"
#include "game_windows.h"
#include "landing.h"
#include "layers.h"
#include "patch.h"
#include "skills.h"
#include "settings.h"
#include "weather.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <utility>

// Addresses and offsets of div.exe 1.0.0.62, see docs/original-engine.md.
namespace {

template <class T> T &at(uintptr_t address) { return *reinterpret_cast<T *>(address); }

constexpr uintptr_t kAgents = 0x658d50;             // object with the agents: array at +0xc, count at +0x10; the player is the first
constexpr uintptr_t kPlayerTable = 0x6098cc, kStatsTable = 0x61ce98;
// The three methods of the player that take health and check for death. The third has one argument more.
constexpr uintptr_t kHitSlots[3] = {0x20, 0x24, 0x28}, kHitTargets[3] = {0x418550, 0x417550, 0x417b40};
constexpr uintptr_t kAwardSlot = 0x50, kAward = 0x42aaf0;
constexpr uintptr_t kRecomputeSlot = 0x04, kRecompute = 0x55b9b0;  // method of the values, derives them from the attributes
constexpr uintptr_t kRelocateSlot = 0x0c, kRelocate = 0x4409b0;
// Three places where equipment wears out in a fight, each time if a random number divided by 50 or 20 leaves less than 1.
constexpr uintptr_t kWearRolls[3] = {0x55a637, 0x55a8a3, 0x55cbf3}, kRandom = 0x5e5dec;
// The limit of the carried weight, (strength + 80) * 20, is calculated anew in many places: 80 is added, then a few instructions multiply. They have room
// for a single one with any factor. The one that only shows the limit in the status window, 0x52de87, is not among them.
struct WeightSite {
    uintptr_t address;      // of the instruction that adds 80
    uint8_t registers;      // operands of the multiplication
    int factor, size;       // of the usual one; all bytes after the addition
    uint8_t usual[11];
};
constexpr WeightSite kWeightSites[] = {
    {0x41c291, 0xd2, 20, 7, {0x8d, 0x14, 0x92, 0x03, 0xd2, 0x03, 0xd2}}, {0x41cfb2, 0xd8, 20, 7, {0x8d, 0x1c, 0x80, 0x03, 0xdb, 0x03, 0xdb}},
    {0x41d165, 0xd8, 20, 7, {0x8d, 0x1c, 0x80, 0x03, 0xdb, 0x03, 0xdb}}, {0x41de0c, 0xe8, 20, 7, {0x8d, 0x2c, 0x80, 0x03, 0xed, 0x03, 0xed}},
    {0x41e15f, 0xe8, 20, 7, {0x8d, 0x2c, 0x80, 0x03, 0xed, 0x03, 0xed}}, {0x42b00b, 0xe8, 20, 7, {0x8d, 0x2c, 0x80, 0x03, 0xed, 0x03, 0xed}},
    {0x422d06, 0xc1, 60, 11, {0x8b, 0xc1, 0xc1, 0xe0, 0x04, 0x2b, 0xc1, 0x03, 0xc0, 0x03, 0xc0}}};
constexpr int kNoLimit = 10'000;                    // times the usual one; three times that still fits into 32 bits
constexpr uint32_t kWarnedFlag = 0x40000000, kOverloadedOffset = 0x224;     // in the flags, and the lowest bit of the other
constexpr uintptr_t kUpdateHint = 0x4a6a60;         // whether the bar warns of weight or worn equipment
constexpr uint32_t kStaminaStoreOffset = 0x354;     // of the character, 300 for each point; the game writes the value that is shown from it
constexpr int kStaminaStore = 300;
constexpr uintptr_t kObjects = 0x658bdc;            // object with the catalogue at +0x1c
constexpr uint32_t kObjectSize = 0x94, kObjectCount = 7208;
constexpr uintptr_t kTexts = 0x744784, kNoText = 0x650fc8, kGetText = 0x504cf0;  // texts of the current language
constexpr int kObjectTexts = 10;
constexpr uintptr_t kInventories = 0x658c0c;        // managers of inventories, an inventory is a manager and a number
constexpr uint32_t kInventoryOffset = 0x240, kManagerOffset = 0x244;
constexpr uintptr_t kOpenInventory = 0x4afb70, kAddObject = 0x4b0cd0, kCloseInventory = 0x4aee90, kDestroyInventory = 0x4af2a0,
                    kItemValues = 0x750cfc, kCreateValues = 0x57a970, kFree = 0x4fa540, kGetProperty = 0x5918b0, kSetProperty = 0x5919e0;
// Bits of an object: worn, amount, chest, usable, movable, with values of its own, small, container.
constexpr uint32_t kWorn = 1 << 1, kAmount = 1 << 3, kChest = 1 << 10, kUsable = 1 << 13, kMovable = 1 << 18, kValues = 1 << 19,
                   kSmall = 1 << 24, kContainer = 1 << 30;
// The only kind of gold that counts as money. The game never asks for the other piles and coins, they are decoration.
constexpr int kGold = 773, kLargestStack = 50000;
constexpr uint32_t kClassOffset = 0x18, kGoldClass = 0x22;
constexpr uintptr_t kStatusPlate = 0x51f8f0;        // returns the status window or null
constexpr uint32_t kStatsOffset = 0x2c, kFlagsOffset = 0x220, kDead = 0x180;
constexpr uint32_t kPoolOffset[kPools] = {0x04, 0x08, 0x8c}, kPoolMaxOffset[kPools] = {0x0c, 0x10, 0x90};
constexpr uint32_t kLevelOffset = 0x1c, kExperienceOffset = 0x94;
constexpr uint32_t kBaseOffset[kAttributes] = {0xa4, 0xa8, 0xac, 0xb4}, kEffectiveOffset[kAttributes] = {0x80, 0x84, 0x88, 0x90};
constexpr int kMaps = 5, kMapWidth = 32768, kMapHeight = 65536;
constexpr int kHighestLevel = 100, kHighestAttribute = 999;
constexpr int kPadding = 100'000'000;
constexpr uintptr_t kGame = 0x658c04, kSetCameraCall = 0x49aa11, kSetCamera = 0x4a3d20, kScreenWidth = 0x64d9b8, kScreenHeight = 0x64d9bc;
constexpr uintptr_t kClock = 0x658c44, kEndPauseCall = 0x5126cc, kEndPause = 0x505b20;    // does nothing while a window of the game holds the pause with its counter
// Points for attributes: functions that take the number of the character.
constexpr uintptr_t kReadPoints = 0x52b7e0, kReadPointsCall = 0x42a8bd, kAddPoints = 0x52b820, kAddPointsCall = 0x42adb6, kSetHint = 0x5207f0, kSetHintCall = 0x42ae0c;
constexpr uint32_t kNumberOffset = 0x214;
constexpr int kMostPoints = 999;
// What the player has discovered: a byte for every corner of the cells of 64 pixels, in the renderer of the game.
constexpr uintptr_t kRenderer = 0x746a58;
constexpr uint32_t kDiscoveredSlot = 0xdc;
constexpr int kCell = 64, kCornersAcross = 513, kCornersDown = 1025, kRevealRadius = 32;
constexpr DWORD kPause = 500;            // ms without a picture of the world, for example while a game is loading

bool g_available = false;
bool g_frozen[kPools]{};
int g_floor[kPools]{};
int g_storeFloor = 0;       // of the finer store of stamina
uint32_t g_player = 0;      // the floors belong to this one
int g_attributeChange[kAttributes]{};
int g_levelUps = 0;
int g_pointChange = 0;
enum Discovery { kNothing, kAround, kWholeMap } g_discovery = kNothing;
bool g_wearsOut = true;
bool g_weightLimited = true;
DWORD g_lastPicture = 0;    // of the world
std::vector<Place> g_places;
const Place *g_destination = nullptr;
std::optional<POINT> g_pointedAt;    // position in the picture to teleport to
std::vector<Item> g_items;
struct Gift { int kind, count; };
std::vector<Gift> g_gifts;
int g_given = -1;
uint32_t g_hitStats = 0;    // values of the player during a hit with frozen health, else 0

struct Player { uint32_t agent, stats; };

// Empty without a loaded game. The tables tell whether the memory still holds what we expect.
Player findPlayer() {
    __try {
        const uint32_t agents = at<uint32_t>(kAgents);
        if (!agents || at<int>(agents + 0x10) < 1 || !at<uint32_t>(agents + 0xc)) return {};
        const uint32_t agent = at<uint32_t>(at<uint32_t>(agents + 0xc));
        if (!agent || at<uint32_t>(agent) != kPlayerTable) return {};
        const uint32_t stats = at<uint32_t>(agent + kStatsOffset);
        if (!stats || at<uint32_t>(stats) != kStatsTable || (at<uint32_t>(agent + kFlagsOffset) & kDead)) return {};
        return {agent, stats};
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return {};
    }
}

// A hit on the player with frozen health: everything happens as usual, but against so much health that nothing kills. Lifting
// the health afterwards would be too late, because the game checks for death within these functions.
template <int Kind, class... Args> int __fastcall onHit(uint32_t agent, int, Args... args) {
    const auto original = reinterpret_cast<int(__thiscall *)(uint32_t, Args...)>(kHitTargets[Kind]);
    if (!g_frozen[kHealth]) return original(agent, args...);
    const Player player = findPlayer();
    if (player.agent != agent) return original(agent, args...);
    int &health = at<int>(player.stats + kPoolOffset[kHealth]);
    const int before = health;
    if (g_hitStats) return original(agent, args...); // a hit within a hit
    g_hitStats = player.stats;
    health = before + kPadding;
    const int result = original(agent, args...);
    health = before;
    g_hitStats = 0;
    return result;
}

// The game recomputes the values in the middle of a hit and limits the health to its maximum. That would undo the above.
void __fastcall onRecompute(uint32_t stats, int) {
    const int health = at<int>(stats + kPoolOffset[kHealth]);
    reinterpret_cast<void(__thiscall *)(uint32_t)>(kRecompute)(stats);
    if (stats == g_hitStats) at<int>(stats + kPoolOffset[kHealth]) = health;
}

int __cdecl onWearRoll() { return g_wearsOut ? reinterpret_cast<int(__cdecl *)()>(kRandom)() : 1; }

bool weightSitesMatch() {
    for (const WeightSite &site : kWeightSites) {
        const uint8_t *code = reinterpret_cast<const uint8_t *>(site.address);
        if (code[0] != 0x83 || code[2] != 80 || memcmp(code + 3, site.usual, site.size)) return false;
    }
    return true;
}

// The named places of the game: 23 bytes of title, title of the kind, count, then x, y, map and name for each.
void readPlaces(const char *file) {
    std::ifstream stream(besideDll(file), std::ios::binary);
    const std::string data{std::istreambuf_iterator<char>(stream), {}};
    uint64_t at = 23;
    auto number = [&] {
        uint32_t value = 0;
        if (at + 4 <= data.size()) memcpy(&value, data.data() + size_t(at), 4);
        at += 4;
        return value;
    };
    at += number();
    for (uint32_t left = number(); left && at + 16 <= data.size(); --left) {
        Place place;
        place.x = number();
        place.y = number();
        place.map = number();
        const uint32_t length = number();
        if (at + length > data.size()) return;
        place.name = data.substr(size_t(at), length).c_str(); // without the closing zero
        at += length;
        if (place.map < 0 || place.map >= kMaps || place.x < 0 || place.x >= kMapWidth || place.y < 0 || place.y >= kMapHeight) continue;
        if (_strnicmp(place.name.c_str(), "stps_", 5) == 0) place.name.erase(0, 5); // where a character starts
        for (char &c : place.name) c = c == '_' || static_cast<unsigned char>(c) < ' ' ? ' ' : c;
        if (!place.name.empty()) g_places.push_back(place);
    }
}

std::string lower(std::string text) {
    CharLowerBuffA(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

template <class T> void sortByName(std::vector<T> &list) {
    std::stable_sort(list.begin(), list.end(), [](const T &a, const T &b) { return lower(a.name) < lower(b.name); });
}

template <class T> std::vector<const T *> findByName(const std::vector<T> &list, const std::string &part) {
    std::vector<const T *> found;
    const std::string wanted = lower(part);
    for (const T &entry : list)
        if (lower(entry.name).find(wanted) != std::string::npos) found.push_back(&entry);
    return found;
}

uint32_t objectOfKind(int kind) { return at<uint32_t>(at<uint32_t>(kObjects) + 0x1c) + kind * kObjectSize; }

void readItems() {
    if (!at<uint32_t>(kObjects) || !at<uint32_t>(at<uint32_t>(kObjects) + 0x1c) || !at<int>(kTexts + 4)) return;
    const auto text = reinterpret_cast<const char *(__thiscall *)(uintptr_t, int, int)>(kGetText);
    std::set<std::string> known;
    for (int kind = 0; kind < static_cast<int>(kObjectCount); ++kind) {
        const uint32_t object = objectOfKind(kind), flags = at<uint32_t>(object);
        if (!(flags & kMovable) || !(flags & (kUsable | kSmall)) || (flags & (kChest | kContainer))) continue;
        if (at<uint32_t>(object + kClassOffset) == kGoldClass && kind != kGold) continue;
        const char *name = text(kTexts, kObjectTexts, kind);
        if (!name || name == at<const char *>(kNoText) || !*name || *name == '?') continue;
        // Many kinds differ in their picture only. Flags and values come first, the clothing code is at +0x3c.
        std::string look = name;
        look.append(reinterpret_cast<const char *>(object), 0x14).append(reinterpret_cast<const char *>(object + 0x3c), 16);
        if (known.insert(look).second) g_items.push_back({name, kind});
    }
    sortByName(g_items);
}

// The same steps as 0x434819, the command "add # instances of object # to inventory" of the scripts.
bool give(uint32_t agent, const Gift &gift) {
    struct { uint32_t flags; uint8_t values[16]; } object;
    memcpy(&object, reinterpret_cast<const void *>(objectOfKind(gift.kind)), sizeof object);
    if (object.flags & kValues) {
        // Damage, durability and so on, in the plain version. Without them the game would stack equal pieces of equipment.
        reinterpret_cast<uint32_t(__thiscall *)(uintptr_t, int, void *, int, int)>(kCreateValues)(kItemValues, gift.kind, &object, 1, 1);
    } else if (!(object.flags & kWorn)) {
        int amount = gift.count;
        if (object.flags & kAmount) amount *= reinterpret_cast<int(__cdecl *)(void *, uint32_t, int)>(kGetProperty)(object.values, object.flags, 3);
        amount = std::clamp(amount, 1, kLargestStack);
        reinterpret_cast<void(__cdecl *)(void *, uint32_t *, int, int, int)>(kSetProperty)(object.values, &object.flags, 3, amount >> 8, amount & 0xff);
    }
    const uint32_t manager = at<uint32_t>(at<uint32_t>(kInventories) + 4 * at<uint32_t>(agent + kManagerOffset));
    const uint32_t inventory = reinterpret_cast<uint32_t(__thiscall *)(uint32_t, uint32_t)>(kOpenInventory)(manager, at<uint32_t>(agent + kInventoryOffset));
    if (!inventory) return false;
    // Where it lies in the window of the inventory. Side by side, so nothing hides below the rest.
    static int count = 0;
    const int x = 30 + 48 * (count % 5), y = 30 + 48 * (count / 5 % 3);
    ++count;
    reinterpret_cast<int(__thiscall *)(uint32_t, int, int, int, void *, int, int, int)>(kAddObject)(inventory, x, y, gift.kind, &object, -1, 0, 0);
    if (!reinterpret_cast<int(__thiscall *)(uint32_t, int)>(kCloseInventory)(inventory, 1)) return true;
    reinterpret_cast<void(__thiscall *)(uint32_t)>(kDestroyInventory)(inventory);
    reinterpret_cast<void(__cdecl *)(uint32_t)>(kFree)(inventory);
    return true;
}

// The same steps as 0x508440, where the game applies the points the player has distributed.
void applyAttributes(uint32_t stats) {
    bool changed = false;
    for (int i = 0; i < kAttributes; ++i) {
        int &value = at<int>(stats + kBaseOffset[i]);
        const int wanted = std::clamp(value + g_attributeChange[i], std::min(value, 1), std::max(value, kHighestAttribute));
        changed |= wanted != value;
        value = wanted;
        g_attributeChange[i] = 0;
    }
    if (!changed) return;
    reinterpret_cast<void(__thiscall *)(uint32_t)>(at<uint32_t>(at<uint32_t>(stats) + 4))(stats);
    if (const uint32_t plate = reinterpret_cast<uint32_t(__cdecl *)()>(kStatusPlate)())
        reinterpret_cast<void(__thiscall *)(uint32_t, int)>(at<uint32_t>(at<uint32_t>(plate) + 0x34))(plate, 1);
}

int readPoints(uint32_t agent) { return reinterpret_cast<int(__cdecl *)(int)>(kReadPoints)(at<uint16_t>(agent + kNumberOffset)); }

void applyPoints(uint32_t agent) {
    const int points = readPoints(agent), change = std::clamp(points + g_pointChange, std::min(points, 0), std::max(points, kMostPoints)) - points;
    g_pointChange = 0;
    if (!change) return;
    reinterpret_cast<void(__cdecl *)(int, int)>(kAddPoints)(at<uint16_t>(agent + kNumberOffset), change);
    const uint32_t plate = reinterpret_cast<uint32_t(__cdecl *)()>(kStatusPlate)();
    if (!plate) return;
    // The button for the status window shines while there are points, as after a level-up (0x42ae0c) and after the last one (0x52bbd1).
    const bool some = points + change > 0;
    reinterpret_cast<void(__thiscall *)(uint32_t, int, int, int, int, int, int, int, int, int)>(kSetHint)(
        plate, 2, some ? 0x12f : 0x81, 8, some ? 0x130 : 0x82, 8, some ? 0x131 : 0xa5, 8, -1, -1);
    reinterpret_cast<void(__thiscall *)(uint32_t, int)>(at<uint32_t>(at<uint32_t>(plate) + 0x34))(plate, 1);
}

void discover(uint32_t agent, bool wholeMap) {
    const uint32_t renderer = at<uint32_t>(kRenderer);
    uint8_t *const corners = renderer ? reinterpret_cast<uint8_t *(__thiscall *)(uint32_t)>(at<uint32_t>(at<uint32_t>(renderer) + kDiscoveredSlot))(renderer) : nullptr;
    if (!corners) return;
    const int x = (at<int>(agent + 4) + at<int>(agent + 0x1c)) / kCell, y = (at<int>(agent + 8) + at<int>(agent + 0x20)) / kCell;
    for (int row = 0; row < kCornersDown; ++row) {
        for (int column = 0; column < kCornersAcross; ++column) {
            if (!wholeMap && (column - x) * (column - x) + (row - y) * (row - y) > kRevealRadius * kRevealRadius) continue;
            uint8_t &corner = corners[row * kCornersAcross + column];
            // Bits 0 to 4 are set where the player has not been. Inside a building the game hides everything else (bit 7) and keeps them in
            // bits 5 and 6 meanwhile. Otherwise the same as 0x53f0b0.
            corner &= corner & 0x80 ? 0x9f : 0xa0;
        }
    }
}

// Gives the missing experience, so the game itself raises the level with points, message and sound.
void applyLevelUp(const Player &player) {
    const int64_t next = at<int>(player.stats + kLevelOffset) + 1;
    if (next > kHighestLevel) return;
    const int64_t needed = 1000 * (next * next * next - next) / 3 - at<int>(player.stats + kExperienceOffset);
    // A little more, because the game computes the level with a rounded cube root.
    const int experience = static_cast<int>(std::max<int64_t>(needed, 0) + 10);
    reinterpret_cast<void(__thiscall *)(uint32_t, int, int)>(kAward)(player.agent, experience, -1);
}

} // namespace

void startCheats() {
    if (!g_settings.cheats || g_available) return;
    bool known = at<uint32_t>(kPlayerTable + kAwardSlot) == kAward && at<uint32_t>(kStatsTable + kRecomputeSlot) == kRecompute &&
                 at<uint32_t>(kPlayerTable + kRelocateSlot) == kRelocate;
    for (const uintptr_t site : kWearRolls) known = known && callMatches(site, kRandom);
    known = known && callMatches(kSetCameraCall, kSetCamera) && callMatches(kReadPointsCall, kReadPoints) && callMatches(kAddPointsCall, kAddPoints) &&
            callMatches(kSetHintCall, kSetHint) && callMatches(kEndPauseCall, kEndPause);
    for (int i = 0; i < 3; ++i) known = known && at<uint32_t>(kPlayerTable + kHitSlots[i]) == kHitTargets[i];
    known = known && weightSitesMatch();
    g_available = known && replaceSlot(kStatsTable + kRecomputeSlot, reinterpret_cast<void *>(&onRecompute)) &&
                  replaceSlot(kPlayerTable + kHitSlots[0], reinterpret_cast<void *>(&onHit<0, int, int, int, int>)) &&
                  replaceSlot(kPlayerTable + kHitSlots[1], reinterpret_cast<void *>(&onHit<1, int, int, int, int>)) &&
                  replaceSlot(kPlayerTable + kHitSlots[2], reinterpret_cast<void *>(&onHit<2, int, int, int, int, int>));
    for (const uintptr_t site : kWearRolls) g_available = g_available && redirectCall(site, kRandom, reinterpret_cast<void *>(&onWearRoll));
    if (g_available) {
        readPlaces("global\\location.000");
        readPlaces("global\\location.001");
        sortByName(g_places);
    }
    logLine(g_available ? "cheats available" : "no cheats, unknown game version");
}

bool cheatsAvailable() { return g_available; }

HeroState heroState() {
    HeroState state;
    const Player player = g_available ? findPlayer() : Player{};
    if (!player.agent) return state;
    state.level = at<int>(player.stats + kLevelOffset);
    state.points = readPoints(player.agent);
    for (int i = 0; i < kPools; ++i) {
        state.pool[i] = at<int>(player.stats + kPoolOffset[i]);
        state.poolMax[i] = at<int>(player.stats + kPoolMaxOffset[i]);
    }
    for (int i = 0; i < kAttributes; ++i) {
        state.attribute[i] = at<int>(player.stats + kBaseOffset[i]);
        state.effective[i] = at<int>(player.stats + kEffectiveOffset[i]);
    }
    return state;
}

bool isFrozen(Pool pool) { return g_frozen[pool]; }

void setFrozen(Pool pool, bool frozen) {
    g_frozen[pool] = frozen && g_available;
    g_floor[pool] = 0;
    if (pool == kStamina) g_storeFloor = 0;
}

bool wearsOut() { return g_wearsOut; }
void setWear(bool on) { g_wearsOut = on || !g_available; }

bool weightLimited() { return g_weightLimited; }

void setWeightLimit(bool on) {
    if (!g_available || on == g_weightLimited) return;
    g_weightLimited = on;
    for (const WeightSite &site : kWeightSites) {
        uint8_t code[sizeof site.usual];
        memset(code, 0x90, sizeof code);
        const int factor = site.factor * kNoLimit;
        code[0] = 0x69;     // multiply by a number
        code[1] = site.registers;
        memcpy(code + 2, &factor, sizeof factor);
        writeCode(site.address + 3, on ? site.usual : code, site.size);
    }
}

std::vector<const Place *> findPlaces(const std::string &part) { return findByName(g_places, part); }

std::vector<const Item *> findItems(const std::string &part) {
    if (g_available && g_items.empty()) readItems();
    return findByName(g_items, part);
}

int takeGiven() { return std::exchange(g_given, -1); }
void giveItem(const Item &item) { g_gifts.push_back({item.kind, 1}); }
void giveGold(int amount) { g_gifts.push_back({kGold, amount}); }

void teleport(const Place &place) { g_destination = &place; }
void teleportTo(POINT position) { g_pointedAt = position; }

// Moving the hero within the loaded part of the map leaves the camera behind. Same calculation as where the game centers it itself.
static void centerCamera(uint32_t agent) {
    const int x = at<int>(agent + 4) + at<int>(agent + 0x1c), y = at<int>(agent + 8) + at<int>(agent + 0x20) - at<int>(agent + 0x14);
    reinterpret_cast<void(__thiscall *)(uint32_t, int, int)>(kSetCamera)(at<uint32_t>(kGame), x - at<int>(kScreenWidth) / 2,
                                                                         y - at<int>(kScreenHeight) / 2);
}

// The map -1 is the current one.
static void relocate(uint32_t agent, int cellX, int cellY, int map) {
    // Cells are 32 pixels wide and high, but the columns run diagonally.
    reinterpret_cast<int(__thiscall *)(uint32_t, int, int, int)>(kRelocate)(agent, cellX + cellY, cellY, map);
    centerCamera(agent);
    // The places around the hero get uncovered only while time passes, so a new place would stay black.
    reinterpret_cast<void(__thiscall *)(uint32_t)>(kEndPause)(at<uint32_t>(kClock));
}

static void relocateTo(uint32_t agent, POINT position) {
    POINT place, cell;
    if (!normalGame() || underWindow(position) || !shownWorldPlace(position, &place)) return;
    const bool onBlack = isBlack(at<int>(agent + 4) + at<int>(agent + 0x1c), at<int>(agent + 8) + at<int>(agent + 0x20));
    if (!findLanding(place, onBlack, &cell)) {
        logLine("teleport to the mouse at %ld,%ld: no free place", place.x, place.y);
        return;
    }
    logLine("teleport to the mouse at %ld,%ld, cell %ld,%ld", place.x, place.y, cell.x, cell.y);
    relocate(agent, cell.x, cell.y, -1);
}

void finishRequests() {
    const Place *const place = std::exchange(g_destination, nullptr);
    const std::optional<POINT> pointedAt = std::exchange(g_pointedAt, std::nullopt);
    const Discovery discovery = std::exchange(g_discovery, kNothing);
    const std::vector<Gift> gifts = std::exchange(g_gifts, {});
    // Not from a menu, the map or while loading.
    const Player player = GetTickCount() - g_lastPicture > kPause ? Player{} : findPlayer();
    finishSkills(player.stats);
    if (discovery && player.agent) discover(player.agent, discovery == kWholeMap);
    if (pointedAt && player.agent) relocateTo(player.agent, *pointedAt);
    if ((!place && gifts.empty()) || !player.agent) return;
    for (const Gift &gift : gifts)
        if (give(player.agent, gift)) g_given = gift.kind;
    if (!place) return;
    logLine("teleport to %s, map %d, %d,%d", place->name.c_str(), place->map, place->x, place->y);
    relocate(player.agent, (place->x + place->y) / 32 - place->y / 32, place->y / 32, place->map);
}

void changeAttribute(Attribute attribute, int by) { g_attributeChange[attribute] += by; }
void levelUp() { ++g_levelUps; }
void changePoints(int by) { g_pointChange += by; }
void reveal(bool wholeMap) { g_discovery = wholeMap ? kWholeMap : kAround; }

void updateCheats() {
    if (!g_available) return;
    const Player player = findPlayer();
    // After loading, the figure may lie at the same address as before. But the world is not drawn meanwhile.
    const DWORD now = GetTickCount();
    if (player.agent != g_player || now - g_lastPicture > kPause) {
        std::fill(std::begin(g_floor), std::end(g_floor), 0);
        g_storeFloor = 0;
        std::fill(std::begin(g_attributeChange), std::end(g_attributeChange), 0);
        g_levelUps = g_pointChange = 0;
    }
    g_lastPicture = now;
    g_player = player.agent;
    if (player.agent) {
        applyAttributes(player.stats);
        applyPoints(player.agent);
        for (; g_levelUps > 0; --g_levelUps) applyLevelUp(player);
        for (int i = 0; i < kPools; ++i) {
            if (!g_frozen[i]) continue;
            int &value = at<int>(player.stats + kPoolOffset[i]);
            g_floor[i] = std::min(std::max(g_floor[i], value), at<int>(player.stats + kPoolMaxOffset[i]));
            value = std::max(value, g_floor[i]);
            if (i != kStamina) continue;
            int &store = at<int>(player.agent + kStaminaStoreOffset);
            g_storeFloor = std::min(std::max(g_storeFloor, store), kStaminaStore * at<int>(player.stats + kPoolMaxOffset[i]));
            store = std::max(store, g_storeFloor);
        }
        // The game takes this back only when something is put down.
        uint32_t &flags = at<uint32_t>(player.agent + kFlagsOffset);
        if (!g_weightLimited && (flags & kWarnedFlag)) {
            flags &= ~kWarnedFlag;
            at<uint32_t>(player.agent + kOverloadedOffset) &= ~1u;
            reinterpret_cast<void(__thiscall *)(uint32_t)>(kUpdateHint)(at<uint32_t>(kGame));
        }
    }
    std::fill(std::begin(g_attributeChange), std::end(g_attributeChange), 0);
    g_levelUps = g_pointChange = 0;
}
