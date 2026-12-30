#include "cheats.h"
#include "panel.h"
#include "skills.h"
#include "weather.h"

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <utility>
#include <vector>

namespace {

// English and German
constexpr const wchar_t *kPoolNames[kPools][2] = {{L"Health", L"Leben"}, {L"Mana", L"Mana"}, {L"Stamina", L"Ausdauer"}};
constexpr const wchar_t *kAttributeNames[kAttributes][2] = {{L"Strength", L"Stärke"}, {L"Agility", L"Geschick"},
                                                            {L"Intelligence", L"Intelligenz"}, {L"Constitution", L"Konstitution"}};

constexpr RECT freezeButton(int i) { return {220, 48 + 32 * i, 340, 76 + 32 * i}; }
constexpr RECT kWearButton = freezeButton(kPools), kWeightButton = freezeButton(kPools + 1), kWeatherButton = freezeButton(kPools + 2);
constexpr int attributeTop(int i) { return 250 + 32 * i; }
constexpr RECT lessButton(int i) { return {196, attributeTop(i), 228, attributeTop(i) + 28}; }
constexpr RECT moreButton(int i) { return {308, attributeTop(i), 340, attributeTop(i) + 28}; }
// Points for attributes and for skills: the lines below the attributes.
constexpr const wchar_t *kPointNames[2][2] = {{L"Bonus points", L"Bonuspunkte"}, {L"Skill points", L"Lernpunkte"}};
constexpr int kSteps[] = {-5, -1, 1, 5};
constexpr RECT pointButton(int i, int step) {
    constexpr int kLeft[] = {146, 180, 272, 306}, kRight[] = {176, 208, 302, 340};
    return {kLeft[step], attributeTop(kAttributes + i), kRight[step], attributeTop(kAttributes + i) + 28};
}
constexpr RECT kGoldButton{94, 452, 214, 480}, kLevelButton{220, 452, 340, 480}, kTeleportButton{24, 485, 179, 513},
               kItemButton{185, 485, 340, 513}, kSkillButton{24, 518, 340, 546}, kMapButton{24, 551, 179, 579}, kAroundButton{185, 551, 340, 579};

// The list of places, things or skills takes the place of everything else.
constexpr int kRows = 14;
constexpr RECT kSearch{24, 50, 340, 78}, kBackButton{220, 562, 340, 590};
constexpr RECT listRow(int i) { return {24, 88 + 34 * i, 340, 116 + 34 * i}; }
// In the line of a skill
constexpr RECT lowerButton(int i) { return {232, listRow(i).top, 262, listRow(i).bottom}; }
constexpr RECT raiseButton(int i) { return {310, listRow(i).top, 340, listRow(i).bottom}; }

std::wstring wide(const std::string &text) {
    std::wstring out(text.size(), L' ');
    MultiByteToWideChar(1252, 0, text.data(), static_cast<int>(text.size()), out.data(), static_cast<int>(out.size()));
    return out;
}

class CheatPanel final : public PanelWindow {
public:
    // At the side, so it does not cover the player figure.
    CheatPanel() : PanelWindow(360, 612, 'H', kRight, {&g_settings.cheatsPlace, "cheats_x", "cheats_y"}) {}

private:
    bool allowed() const override { return cheatsAvailable(); }
    enum View { kMain, kPlaces, kItems, kSkills };

    bool typing() const override { return m_view != kMain; }

    void type(char character) override {
        if (character == '\b') {
            if (!m_search.empty()) m_search.pop_back();
        } else if (static_cast<unsigned char>(character) >= ' ' && character != 0x7F && m_search.size() < 24) {
            m_search += character;
        }
        search();
    }

    bool wheel(int steps) override {
        if (m_view == kMain) return false;
        const int last = std::max(0, listSize() - kRows);
        m_first = std::clamp(m_first - 3 * steps, 0, last);
        redraw();
        return true;
    }

    int listSize() const { return static_cast<int>(m_view == kSkills ? m_skills.size() : m_view == kItems ? m_items.size() : m_places.size()); }

    void search() {
        if (m_view == kSkills) m_skills = findSkills(m_search);
        else if (m_view == kItems) m_items = findItems(m_search);
        else m_places = findPlaces(m_search);
        m_first = 0;
        m_given.clear();
        redraw();
    }

    void openList(View view) {
        m_view = view;
        m_search.clear();
        search();
    }

    void pressList() {
        if (over(kBackButton)) {
            m_view = kMain;
            return;
        }
        for (int i = 0; i < kRows && m_first + i < listSize(); ++i) {
            if (!over(listRow(i))) continue;
            if (m_view == kSkills) {
                const Skill &skill = m_skills[m_first + i];
                if (m_shown.level && over(lowerButton(i))) changeSkill(skill.id, -1);
                if (m_shown.level && over(raiseButton(i))) changeSkill(skill.id, 1);
                continue;
            }
            if (m_view == kPlaces) {
                teleport(*m_places[m_first + i]);
            } else if (m_shown.level) {
                m_given.clear();
                giveItem(*m_items[m_first + i]);
            }
        }
    }

    void press() override {
        redraw();
        if (m_view != kMain) {
            pressList();
            return;
        }
        if (!m_shown.level) return;
        for (int i = 0; i < kPools; ++i)
            if (over(freezeButton(i))) setFrozen(Pool(i), !isFrozen(Pool(i)));
        if (over(kWearButton)) setWear(!wearsOut());
        if (over(kWeightButton)) setWeightLimit(!weightLimited());
        if (rainAvailable() && over(kWeatherButton)) forceWeather(Weather((forcedWeather() + 1) % kWeathers));
        for (int i = 0; i < kAttributes; ++i) {
            if (over(lessButton(i))) changeAttribute(Attribute(i), -1);
            if (over(moreButton(i))) changeAttribute(Attribute(i), 1);
        }
        for (int i = 0; i < 4; ++i) {
            if (over(pointButton(0, i))) changePoints(kSteps[i]);
            if (skillsAvailable() && over(pointButton(1, i))) giveSkillPoints(kSteps[i]);
        }
        if (over(kMapButton)) reveal(true);
        if (over(kAroundButton)) reveal(false);
        if (over(kLevelButton)) levelUp();
        if (over(kGoldButton)) giveGold(1000);
        if (over(kTeleportButton)) openList(kPlaces);
        if (over(kItemButton)) openList(kItems);
        if (skillsAvailable() && over(kSkillButton)) openList(kSkills);
    }

    bool outdated() override {
        const HeroState now = heroState();
        bool changed = memcmp(&now, &m_shown, sizeof now) != 0;
        const int kind = takeGiven();
        for (const Item *item : m_items) {
            if (item->kind != kind) continue;
            m_given = item->name;
            changed = true;
        }
        m_shown = now;
        const int points = skillPoints();
        changed |= points != m_points;
        m_points = points;
        if (isOpen() && m_view == kSkills) {
            std::vector<Skill> skills = findSkills(m_search);
            changed |= skills != m_skills;
            m_skills = std::move(skills);
            m_first = std::clamp(m_first, 0, std::max(0, listSize() - kRows));
        }
        return changed;
    }

    void line(int y) { fill(scaled(RECT{24, y, 340, y + 1}), kFrame); }

    void drawSkill(int i) {
        const Skill &skill = m_skills[m_first + i];
        const RECT r = listRow(i);
        if (!skill.rank) SetTextColor(m_dc, kFrame);
        text(wide(skill.name).c_str(), {24, r.top, 230, r.bottom}, 14, DT_LEFT);
        wchar_t rank[16];
        if (skill.bonus) swprintf(rank, 16, L"%d +%d", skill.rank, skill.bonus);
        else swprintf(rank, 16, L"%d", skill.rank);
        text(rank, {262, r.top, 310, r.bottom}, 14, DT_CENTER);
        SetTextColor(m_dc, kText);
        if (skill.rank > 0) button(lowerButton(i), L"−");
        if (skill.rank < kMostRanks) button(raiseButton(i), L"+");
    }

    void drawList() {
        text(m_view == kSkills ? tr(L"Skills and spells", L"Fertigkeiten und Zauber") : m_view == kItems ? tr(L"Items", L"Gegenstände") : L"Teleport", {24, 10, 300, 38}, 20, DT_LEFT);
        box(scaled(kSearch), kGroove);
        text(m_search.empty() ? tr(L"Type to search", L"Suchbegriff tippen") : (wide(m_search) + L"|").c_str(), {32, kSearch.top, 332, kSearch.bottom}, 15, DT_LEFT);
        for (int i = 0; i < kRows && m_first + i < listSize(); ++i) {
            const RECT r = listRow(i);
            if (m_view == kSkills) {
                drawSkill(i);
                continue;
            }
            box(scaled(r), over(r) ? kButtonHot : kRow);
            wchar_t note[16];
            if (m_view == kItems) swprintf(note, 16, tr(L"No. %d", L"Nr. %d"), m_items[m_first + i]->kind);
            else swprintf(note, 16, tr(L"Map %d", L"Karte %d"), m_places[m_first + i]->map + 1);
            text(wide(m_view == kItems ? m_items[m_first + i]->name : m_places[m_first + i]->name).c_str(), {32, r.top, 270, r.bottom}, 14, DT_LEFT);
            text(note, {270, r.top, 332, r.bottom}, 12, DT_RIGHT);
        }
        wchar_t count[48];
        swprintf(count, 48, tr(L"%d found, wheel scrolls", L"Treffer: %d, Mausrad blättert"), listSize());
        text(m_given.empty() ? count : (std::wstring(tr(L"Received: ", L"Erhalten: ")) + wide(m_given)).c_str(), {24, kBackButton.top, 216, kBackButton.bottom}, 12, DT_LEFT);
        button(kBackButton, tr(L"Back", L"Zurück"));
    }

    void draw() override {
        text(tr(L"Close: Ctrl+H or Esc", L"Schließen: Strg+H oder Esc"), {24, 588, 210, 608}, 11, DT_LEFT);
        if (m_view != kMain) {
            drawList();
            return;
        }
        text(L"Cheats", {24, 10, 300, 38}, 20, DT_LEFT);
        if (!m_shown.level) {
            text(tr(L"No game loaded, or the hero is dead", L"Kein Spiel geladen oder Figur tot"), {24, 60, 340, 100}, 15, DT_LEFT);
            return;
        }
        text(tr(L"Teleport to the mouse: Ctrl+T", L"Teleport zur Maus: Strg+T"), {120, 12, 310, 38}, 11, DT_RIGHT);
        wchar_t value[32];
        for (int i = 0; i < kPools; ++i) {
            const RECT r = freezeButton(i);
            text(tr(kPoolNames[i][0], kPoolNames[i][1]), {24, r.top, 110, r.bottom}, 15, DT_LEFT);
            swprintf(value, 32, L"%d / %d", m_shown.pool[i], m_shown.poolMax[i]);
            text(value, {100, r.top, 208, r.bottom}, 15, DT_RIGHT);
            button(r, isFrozen(Pool(i)) ? tr(L"Frozen", L"Eingefroren") : tr(L"Freeze", L"Einfrieren"), isFrozen(Pool(i)));
        }
        text(tr(L"Wear in combat", L"Verschleiß im Kampf"), {24, kWearButton.top, 216, kWearButton.bottom}, 15, DT_LEFT);
        button(kWearButton, wearsOut() ? tr(L"Turn off", L"Abschalten") : tr(L"Off", L"Abgeschaltet"), !wearsOut());
        text(tr(L"Weight limit", L"Tragegrenze"), {24, kWeightButton.top, 216, kWeightButton.bottom}, 15, DT_LEFT);
        button(kWeightButton, weightLimited() ? tr(L"Turn off", L"Abschalten") : tr(L"Off", L"Abgeschaltet"), !weightLimited());
        if (rainAvailable()) {
            const Weather weather = forcedWeather();
            text(tr(L"Weather", L"Wetter"), {24, kWeatherButton.top, 216, kWeatherButton.bottom}, 15, DT_LEFT);
            button(kWeatherButton, weather == kRain ? tr(L"Rain", L"Regen") : weather == kStorm ? tr(L"Storm", L"Sturm") : L"Normal", weather != kFromGame);
        }
        line(242);
        for (int i = 0; i < kAttributes; ++i) {
            const int top = attributeTop(i), bonus = m_shown.effective[i] - m_shown.attribute[i];
            text(tr(kAttributeNames[i][0], kAttributeNames[i][1]), {24, top, 190, top + 28}, 15, DT_LEFT);
            if (bonus) swprintf(value, 32, L"%d (%+d)", m_shown.attribute[i], bonus);
            else swprintf(value, 32, L"%d", m_shown.attribute[i]);
            text(value, {228, top, 308, top + 28}, 15, DT_CENTER);
            button(lessButton(i), L"−");
            button(moreButton(i), L"+");
        }
        for (int i = 0; i < (skillsAvailable() ? 2 : 1); ++i) {
            const int top = attributeTop(kAttributes + i), points = i ? m_points : m_shown.points;
            text(tr(kPointNames[i][0], kPointNames[i][1]), {24, top, 138, top + 28}, 15, DT_LEFT);
            swprintf(value, 32, L"%d", points);
            text(value, {208, top, 272, top + 28}, 15, DT_CENTER);
            for (int step = 0; step < 4; ++step) {
                static constexpr const wchar_t *kLabels[] = {L"−5", L"−", L"+", L"+5"};
                if (points > 0 || kSteps[step] > 0) button(pointButton(i, step), kLabels[step]);
            }
        }
        line(444);
        swprintf(value, 32, tr(L"Level %d", L"Stufe %d"), m_shown.level);
        text(value, {24, kLevelButton.top, 92, kLevelButton.bottom}, 15, DT_LEFT);
        button(kLevelButton, tr(L"Level +1", L"Stufe +1"));
        button(kGoldButton, L"Gold +1000");
        button(kTeleportButton, L"Teleport …");
        button(kItemButton, tr(L"Items …", L"Gegenstände …"));
        if (skillsAvailable()) button(kSkillButton, tr(L"Skills and spells …", L"Fertigkeiten und Zauber …"));
        button(kMapButton, tr(L"Reveal the map", L"Karte aufdecken"));
        button(kAroundButton, tr(L"Reveal nearby", L"Nähe aufdecken"));
    }

    HeroState m_shown;
    View m_view = kMain;
    std::string m_search, m_given;
    std::vector<const Place *> m_places;
    std::vector<const Item *> m_items;
    std::vector<Skill> m_skills;
    int m_first = 0;
    int m_points = 0;       // to learn skills
};

} // namespace

PanelWindow &cheatPanel() {
    static CheatPanel panel;
    return panel;
}
