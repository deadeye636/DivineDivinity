// The skills of the player for the cheat window. Spells are skills, too.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct Skill {
    int id = 0;
    std::string name;       // in the language of the game
    int rank = 0;           // bought with points, 0 to 5
    int bonus = 0;          // further ranks from equipment
    bool operator==(const Skill &o) const { return id == o.id && rank == o.rank && bonus == o.bonus && name == o.name; }
};
constexpr int kMostRanks = 5;

void startSkills();         // checks whether this is the known version of the game
bool skillsAvailable();
int skillPoints();          // not spent yet
// Skills whose name contains the text, in alphabetical order.
std::vector<Skill> findSkills(const std::string &part);

// These happen with the next finishSkills.
void giveSkillPoints(int count);     // or takes them, down to 0
void changeSkill(int id, int by);   // by one rank
// `stats`: address of the values of the player, 0 without a game. Not in the middle of a picture.
void finishSkills(uint32_t stats);
