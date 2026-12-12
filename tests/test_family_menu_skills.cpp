/*
 * The family menu's Skills section (#1895, spec #1890).
 *
 * Checks what the viewer would see: every known skill with its current and
 * maximum value, weapon skills first, then secondary skills, then the rest,
 * each group by name; professions listed among the rest; a long name cut with
 * its values kept; paging like the other sections; the "nothing here" row for
 * a member with no skills; and the section's place in each member's section
 * list.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_family_menu.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace OverseerDecisions;

namespace
{

int failures = 0;

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

// The core's skill line categories, as the skill line store spells them.
constexpr int WEAPON = 6;
constexpr int CLASS = 7;
constexpr int ARMOR = 8;
constexpr int SECONDARY = 9;
constexpr int LANGUAGES = 10;
constexpr int PROFESSION = 11;

FamilySkill Skill(std::uint32_t id, std::string const& name, int category, std::uint32_t value, std::uint32_t maximum)
{
    FamilySkill skill;
    skill.id = id;
    skill.name = name;
    skill.category = category;
    skill.value = value;
    skill.maxValue = maximum;
    return skill;
}

// A fixed reading, in the scrambled order a skill map hands it over.
std::vector<FamilySkill> Reading()
{
    return {
        Skill(164, "Blacksmithing", PROFESSION, 210, 225),
        Skill(98, "Language: Common", LANGUAGES, 300, 300),
        Skill(185, "Cooking", SECONDARY, 75, 150),
        Skill(43, "Swords", WEAPON, 180, 200),
        Skill(26, "Arms", CLASS, 1, 1),
        Skill(129, "First Aid", SECONDARY, 150, 150),
        Skill(44, "Axes", WEAPON, 200, 200),
        Skill(293, "Plate Mail", ARMOR, 1, 1),
        Skill(186, "Mining", PROFESSION, 225, 225),
        Skill(356, "Fishing", SECONDARY, 1, 75),
        Skill(95, "Defense", WEAPON, 200, 200),
    };
}

void Grouping()
{
    Check("weapons are group 0", FamilyMenuSkillGroup(WEAPON) == 0);
    Check("secondary skills are group 1", FamilyMenuSkillGroup(SECONDARY) == 1);
    for (int category : {CLASS, ARMOR, LANGUAGES, PROFESSION, 5, 12, -1, 0})
        Check("every other category is the rest", FamilyMenuSkillGroup(category) == 2);
}

void Order()
{
    std::vector<FamilyMenuRow> const rows = FamilyMenuSkillRows(Reading());
    std::vector<std::string> const expected = {
        // Weapons, by name.
        "Axes 200 / 200", "Defense 200 / 200", "Swords 180 / 200",
        // Secondary skills, by name.
        "Cooking 75 / 150", "First Aid 150 / 150", "Fishing 1 / 75",
        // The rest, by name, the professions among them.
        "Arms 1 / 1", "Blacksmithing 210 / 225", "Language: Common 300 / 300", "Mining 225 / 225",
        "Plate Mail 1 / 1",
    };
    Check("one row for each named skill", rows.size() == expected.size());
    for (std::size_t i = 0; i < rows.size() && i < expected.size(); ++i)
        if (rows[i].text != expected[i])
        {
            std::printf("FAIL row %zu reads \"%s\", not \"%s\"\n", i, rows[i].text.c_str(), expected[i].c_str());
            ++failures;
        }
    for (FamilyMenuRow const& row : rows)
        Check("a skill row is a plain row", row.key == 0 && row.tag == 0);

    std::vector<FamilySkill> reversed = Reading();
    std::vector<FamilySkill> const forward = reversed;
    reversed.assign(forward.rbegin(), forward.rend());
    std::vector<FamilyMenuRow> const again = FamilyMenuSkillRows(reversed);
    bool same = again.size() == rows.size();
    for (std::size_t i = 0; same && i < rows.size(); ++i)
        same = again[i].text == rows[i].text;
    Check("the order does not depend on the order read", same);

    std::vector<FamilyMenuRow> const twins =
        FamilyMenuSkillRows({Skill(9, "Twin", WEAPON, 2, 5), Skill(3, "Twin", WEAPON, 1, 5)});
    Check("two lines of one name are listed by line id",
          twins.size() == 2 && twins[0].text == "Twin 1 / 5" && twins[1].text == "Twin 2 / 5");
}

void Professions()
{
    std::vector<FamilyMenuRow> const rows = FamilyMenuSkillRows(Reading());
    bool blacksmithing = false;
    bool mining = false;
    for (FamilyMenuRow const& row : rows)
    {
        blacksmithing = blacksmithing || row.text == "Blacksmithing 210 / 225";
        mining = mining || row.text == "Mining 225 / 225";
    }
    Check("primary professions appear among the skills, with their value and maximum", blacksmithing && mining);
}

void RowText()
{
    Check("a row reads its value over its maximum",
          FamilyMenuSkillRow(Skill(43, "Swords", WEAPON, 1, 5)).text == "Swords 1 / 5");
    std::string const longName(80, 'a');
    std::string const cut = FamilyMenuSkillRow(Skill(1, longName, WEAPON, 299, 300)).text;
    Check("a long name is cut and keeps its values",
          cut.size() == FAMILY_MENU_ROW_WIDTH && cut.compare(cut.size() - 10, 10, " 299 / 300") == 0 &&
              cut.find("...") != std::string::npos);
    Check("a skill with no name is not listed",
          FamilyMenuSkillRows({Skill(1, "", WEAPON, 1, 5), Skill(2, "Maces", WEAPON, 1, 5)}).size() == 1);
}

void Paging()
{
    std::vector<FamilyMenuRow> const rows = FamilyMenuSkillRows(Reading());
    FamilyMenuPage const first = FamilyMenuBuildPage(FamilyMenuSkillsTitle("Alpha", rows.size()), rows, 0, true);
    Check("eleven skills make two pages", first.pages == 2 && first.rows.size() == 10 && first.next && !first.previous);
    Check("the Skills header counts the skills listed", first.header == "Alpha's skills: 11 known, page 1 of 2");
    FamilyMenuPage const second = FamilyMenuBuildPage(FamilyMenuSkillsTitle("Alpha", rows.size()), rows, 1, true);
    Check("the second page holds the last skill", second.rows.size() == 1 && second.rows[0].text == "Plate Mail 1 / 1" &&
                                                      second.previous && !second.next && second.back && second.close);
}

void Empty()
{
    std::vector<FamilyMenuRow> const rows = FamilyMenuSkillRows({});
    Check("no skills give no rows", rows.empty());
    FamilyMenuPage const page = FamilyMenuBuildPage(FamilyMenuSkillsTitle("Alpha", rows.size()), rows, 0, true);
    Check("no skills show the nothing-here row", page.rows.size() == 1 && page.rows[0].text == FAMILY_MENU_NOTHING_HERE);
    Check("no skills read 0 known", page.header == "Alpha's skills: 0 known, page 1 of 1");
}

void SectionList()
{
    std::vector<FamilyMenuRow> const sections = FamilyMenuSectionRows();
    std::size_t overview = sections.size();
    std::size_t skills = sections.size();
    std::size_t bags = sections.size();
    unsigned listed = 0;
    for (std::size_t i = 0; i < sections.size(); ++i)
    {
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Overview))
            overview = i;
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Bags))
            bags = i;
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Skills))
        {
            skills = i;
            ++listed;
            Check("the Skills entry reads Skills", sections[i].text == "Skills");
        }
    }
    Check("Skills is listed once", listed == 1);
    Check("Skills comes right after Overview and before Bags",
          overview == 0 && skills == overview + 1 && bags == skills + 1);

    std::uint32_t sender = 0;
    std::uint32_t action = 0;
    FamilyMenuChoice back;
    Check("a Skills page packs", FamilyMenuPack({42, FamilyMenuSection::Skills, 0, 1}, sender, action));
    Check("a Skills page unpacks to the same page", FamilyMenuUnpack(sender, action, back) && back.member == 42 &&
                                                        back.section == FamilyMenuSection::Skills && back.page == 1);
    Check("a Skills page with no member is rejected",
          !FamilyMenuPack({0, FamilyMenuSection::Skills, 0, 0}, sender, action));
}

}  // namespace

int main()
{
    Grouping();
    Order();
    Professions();
    RowText();
    Paging();
    Empty();
    SectionList();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("PASS family menu skills section\n");
    return 0;
}
