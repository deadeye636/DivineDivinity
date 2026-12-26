#include "skills.h"
#include "patch.h"
#include "settings.h"

#include <algorithm>
#include <utility>

namespace {

// Addresses in div.exe 1.0.0.62, see docs/original-engine.md.
constexpr uintptr_t kManager = 0x7467fc;    // skills at +4, their number at +8, points at +0x20
constexpr uintptr_t kGivePoints = 0x5421f0, kGivePointsCall = 0x42ad47, kRaise = 0x5443c0, kRaiseCall = 0x587b37, kLower = 0x544140, kLowerCall = 0x55bd05;
// In a skill. The rank with equipment is one more than kValue / 20, if it is learned at all.
constexpr int kName = 4, kValue = 0x20, kNumber = 0x2c, kId = 0x30, kLearned = 0x34, kBought = 0x4c;
constexpr int kRankSize = 20, kMostSkills = 96;

bool g_available = false;
int g_points = 0;
std::vector<std::pair<int, int>> g_changes;     // id and direction

template <class T> T &at(uintptr_t address) { return *reinterpret_cast<T *>(address); }

int readSkills(uint32_t *skills) {
    __try {
        const uint32_t manager = at<uint32_t>(kManager);
        const int count = manager ? at<int>(manager + 8) : 0;
        if (count < 1 || count > kMostSkills) return 0;
        for (int i = 0; i < count; ++i) skills[i] = at<uint32_t>(at<uint32_t>(manager + 4) + 4 * i);
        return count;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool readName(uint32_t skill, char *name, int size) {
    __try {
        const char *text = at<const char *>(skill + kName);
        if (!text || !*text) return false;
        strncpy_s(name, size, text, _TRUNCATE);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int boughtRank(uint32_t skill) { return at<int>(skill + kLearned) ? std::clamp(at<int>(skill + kBought) / kRankSize, 0, kMostRanks) : 0; }

std::string lower(std::string text) {
    CharLowerBuffA(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

} // namespace

void startSkills() {
    if (g_available) return;
    g_available = callMatches(kGivePointsCall, kGivePoints) && callMatches(kRaiseCall, kRaise) && callMatches(kLowerCall, kLower);
    if (!g_available) logLine("no cheats for skills, unknown game version");
}

bool skillsAvailable() { return g_available; }

int skillPoints() {
    uint32_t skills[kMostSkills];
    return g_available && readSkills(skills) ? at<int>(at<uint32_t>(kManager) + 0x20) : 0;
}

std::vector<Skill> findSkills(const std::string &part) {
    std::vector<Skill> found;
    uint32_t skills[kMostSkills];
    const std::string wanted = lower(part);
    for (int i = 0, count = g_available ? readSkills(skills) : 0; i < count; ++i) {
        char name[64];
        if (!skills[i] || !readName(skills[i], name, sizeof name) || lower(name).find(wanted) == std::string::npos) continue;
        Skill s{at<int>(skills[i] + kId), name, boughtRank(skills[i])};
        if (at<int>(skills[i] + kLearned)) s.bonus = std::max(0, at<int>(skills[i] + kValue) / kRankSize + 1 - s.rank);
        found.push_back(s);
    }
    std::stable_sort(found.begin(), found.end(), [](const Skill &a, const Skill &b) { return lower(a.name) < lower(b.name); });
    return found;
}

void giveSkillPoints(int count) { g_points += count; }
void changeSkill(int id, int by) { g_changes.push_back({id, by}); }

void finishSkills(uint32_t stats) {
    int points = std::exchange(g_points, 0);
    const auto changes = std::exchange(g_changes, {});
    if (!points && changes.empty()) return;
    uint32_t skills[kMostSkills];
    const int count = g_available && stats ? readSkills(skills) : 0;
    if (!count) return;
    const uint32_t manager = at<uint32_t>(kManager);
    points = std::max(points, -std::max(0, at<int>(manager + 0x20)));
    if (points) reinterpret_cast<void(__thiscall *)(uint32_t, int)>(kGivePoints)(manager, points);
    for (const auto &[id, by] : changes) {
        const auto skill = std::find_if(skills, skills + count, [id = id](uint32_t s) { return s && at<int>(s + kId) == id; });
        if (skill == skills + count) continue;
        const int rank = boughtRank(*skill);
        if (by > 0 && rank < kMostRanks) {
            int &left = at<int>(manager + 0x20);
            const int before = left++;      // the game takes one point for it
            reinterpret_cast<void(__thiscall *)(uint32_t, int)>(kRaise)(manager, id);
            left = before;
        } else if (by < 0 && rank > 0) {
            // Made for equipment that is taken off. It never goes below what was bought, so that goes first.
            at<int>(*skill + kBought) -= kRankSize;
            reinterpret_cast<void(__thiscall *)(uint32_t, int, int)>(kLower)(manager, at<int>(*skill + kNumber), -kRankSize);
            // Some skills change the values of the player.
            reinterpret_cast<void(__thiscall *)(uint32_t)>(at<uint32_t>(at<uint32_t>(stats) + 4))(stats);
        }
    }
}
