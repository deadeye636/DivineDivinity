#include "landing.h"
#include "weather.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace {

// Addresses in div.exe 1.0.0.62, see docs/original-engine.md.
constexpr uintptr_t kGrid = 0x74eca0;       // object with the cells for walking at +8
constexpr int kSize = 32, kRowLength = 1024, kFirst = 4, kRight = 0x7f00, kBottom = 0xff00;     // the limits the game uses itself
constexpr int kBlocked = 1, kBlockedForPlayer = 2, kClosedDoor = 4, kSomebody = 0x10, kRaised = 0x400;
constexpr int kHighestStep = 0x50;          // in units of the cells, 4 pixels each
constexpr int kAcross = 10, kUp = 10, kDown = 32;   // cells to look at around the place; more below, because high ones are shown further up
constexpr size_t kRoom = 40;                // so many connected cells are no gap between walls any more

struct Cell { uint16_t search, flags, node; uint8_t object, terrain; };

const Cell *cellAt(int x, int y) {
    if (y < kFirst || x < 0 || x * kSize >= kRight || y * kSize >= kBottom) return nullptr;
    const uintptr_t grid = *reinterpret_cast<const uint32_t *>(kGrid);
    if (!grid) return nullptr;
    return *reinterpret_cast<const Cell *const *>(grid + 8) + y * kRowLength + x + y;   // the columns run diagonally
}

// The hero stands in the middle of a cell. The diagonal columns put it at a whole multiple of the size across.
POINT middleOf(int x, int y) { return {x * kSize, y * kSize + kSize / 2}; }

int heightOf(const Cell &cell) { return 4 * (cell.object + cell.terrain); }

const Cell *freeCell(int x, int y, int blockers, bool onBlack) {
    const Cell *cell = cellAt(x, y);
    if (!cell || (cell->flags & blockers)) return nullptr;
    const POINT middle = middleOf(x, y);
    return onBlack || !isBlack(middle.x, middle.y) ? cell : nullptr;
}

// The same rule as in the game, 0x56f3c0.
bool canStep(const Cell &from, const Cell &to) {
    return !(to.flags & kRaised) || to.object + to.terrain - from.object <= kHighestStep;
}

// Whether one can walk away from there. A closed door does not count, it can be opened.
bool hasRoom(POINT start, bool onBlack) {
    std::vector<POINT> found{start};
    for (size_t i = 0; i < found.size(); ++i) {
        const POINT from = found[i];
        // The cells that share an edge. Up and down they do so along the diagonal columns.
        for (const auto &[x, y] : {POINT{1, 0}, POINT{-1, 0}, POINT{-1, 1}, POINT{1, -1}}) {
            const POINT to{from.x + x, from.y + y};
            const Cell *cell = freeCell(to.x, to.y, kBlocked | kBlockedForPlayer, onBlack);
            if (!cell || !canStep(*cellAt(from.x, from.y), *cell)) continue;
            if (std::any_of(found.begin(), found.end(), [&](POINT p) { return p.x == to.x && p.y == to.y; })) continue;
            found.push_back(to);
            if (found.size() >= kRoom) return true;
        }
    }
    return false;
}

} // namespace

bool findLanding(POINT place, bool onBlack, POINT *cell) {
    struct Candidate { POINT cell; int distance; };
    std::vector<Candidate> candidates;
    const int column = (place.x + kSize / 2) / kSize, row = place.y / kSize;
    for (int y = row - kUp; y <= row + kDown; ++y)
        for (int x = column - kAcross; x <= column + kAcross; ++x) {
            const Cell *free = freeCell(x, y, kBlocked | kBlockedForPlayer | kClosedDoor | kSomebody, onBlack);
            if (!free) continue;
            const POINT middle = middleOf(x, y);
            const int dx = middle.x - place.x, dy = middle.y - heightOf(*free) - place.y;
            const int distance = dx * dx + dy * dy;
            if (distance <= kAcross * kSize * kAcross * kSize) candidates.push_back({{x, y}, distance});
        }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) { return a.distance < b.distance; });
    for (const Candidate &c : candidates)
        if (hasRoom(c.cell, onBlack)) {
            *cell = c.cell;
            return true;
        }
    return false;
}
