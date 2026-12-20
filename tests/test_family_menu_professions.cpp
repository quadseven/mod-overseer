/*
 * The family menu's Professions section (spec #1890).
 *
 * Checks what the viewer would see: each primary profession, then each
 * secondary one (Cooking, First Aid and Fishing), each with its current and
 * maximum skill and the recipes known in it, in an order that never depends
 * on the order the skill map hands over; plain rows, so choosing one leaves
 * the viewer on the same page; a header that counts the primary and
 * secondary professions; the "nothing here" row for a member with none; the
 * section's choice round-tripping through pack and unpack; and the section's
 * place in each member's section list, right before Recipes.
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
constexpr int SECONDARY = 9;
constexpr int PROFESSION = 11;

// The section's number is a wire contract inside the gossip action, so the
// test pins it as its own oracle: the next free number after Recipes (10).
constexpr std::uint32_t SECTION_PROFESSIONS = 11;

FamilyProfession Profession(std::uint32_t skillLine, std::string const& name, int category, std::uint32_t value,
                            std::uint32_t maximum, std::uint32_t recipes)
{
    FamilyProfession profession;
    profession.skillLine = skillLine;
    profession.name = name;
    profession.category = category;
    profession.value = value;
    profession.maxValue = maximum;
    profession.recipes = recipes;
    return profession;
}

// A fixed reading in the scrambled order a skill map hands it over: two
// primaries and the three secondary professions, one of them unnamed.
std::vector<FamilyProfession> Professions()
{
    return {
        Profession(185, "Cooking", SECONDARY, 75, 150, 3),
        Profession(186, "Mining", PROFESSION, 225, 225, 0),
        Profession(356, "Fishing", SECONDARY, 1, 75, 0),
        Profession(164, "Blacksmithing", PROFESSION, 210, 225, 9),
        Profession(129, "First Aid", SECONDARY, 150, 150, 5),
        Profession(999, "", PROFESSION, 10, 75, 1),
    };
}

void Rows()
{
    std::vector<FamilyMenuRow> const rows = FamilyMenuProfessionsRows(Professions());
    std::vector<std::string> const expected = {
        // The primary professions, by name.
        "Blacksmithing 210 / 225, 9 recipes", "Mining 225 / 225, 0 recipes",
        // The secondary professions, by name.
        "Cooking 75 / 150, 3 recipes", "First Aid 150 / 150, 5 recipes", "Fishing 1 / 75, 0 recipes",
    };
    Check("one row for each named profession", rows.size() == expected.size());
    for (std::size_t i = 0; i < rows.size() && i < expected.size(); ++i)
        if (rows[i].text != expected[i])
        {
            std::printf("FAIL row %zu reads \"%s\", not \"%s\"\n", i, rows[i].text.c_str(), expected[i].c_str());
            ++failures;
        }
    for (FamilyMenuRow const& row : rows)
        Check("a Professions row is plain and opens nothing", row.tag == 0 && row.key == 0);

    std::vector<FamilyProfession> const forward = Professions();
    std::vector<FamilyProfession> const reversed(forward.rbegin(), forward.rend());
    std::vector<FamilyMenuRow> const again = FamilyMenuProfessionsRows(reversed);
    bool same = again.size() == rows.size();
    for (std::size_t i = 0; same && i < rows.size(); ++i)
        same = again[i].text == rows[i].text;
    Check("the order does not depend on the order read", same);

    // The Recipes picker reads the same professions: the two sections show
    // the same names, values and counts, in the same order.
    std::vector<FamilyMenuRow> const picker = FamilyMenuProfessionRows(Professions());
    bool agree = picker.size() == rows.size();
    for (std::size_t i = 0; agree && i < rows.size(); ++i)
        agree = picker[i].text == rows[i].text;
    Check("the Professions rows agree with the Recipes picker", agree);

    // The expected cut is written out by hand from the menu's width contract,
    // never read from the cutter: a row is 48 characters, the suffix
    // " 300 / 300, 41 recipes" takes 22, so the name keeps 26, which is 23
    // letters and the three-dot marker.
    std::string const longName(80, 'a');
    std::string const expectedCut = std::string(23, 'a') + "..." + " 300 / 300, 41 recipes";
    std::vector<FamilyMenuRow> const cut =
        FamilyMenuProfessionsRows({Profession(333, longName, PROFESSION, 300, 300, 41)});
    Check("the hand-written cut fills the 48-character row", expectedCut.size() == 48);
    Check("a long name is cut to the row width and its values kept",
          cut.size() == 1 && cut[0].text == expectedCut);
}

void Title()
{
    // Counted by hand from the fixture: Blacksmithing and Mining are primary;
    // Cooking, First Aid and Fishing are secondary; the unnamed primary is
    // not listed, so it is not counted.
    Check("the header counts the primary and secondary professions",
          FamilyMenuProfessionsTitle("Alpha", Professions()) == "Alpha's professions: 2 primary, 3 secondary");
    Check("a member with none reads none",
          FamilyMenuProfessionsTitle("Alpha", {}) == "Alpha's professions: 0 primary, 0 secondary");
}

void Pages()
{
    FamilyMenuPage const page = FamilyMenuBuildPage(FamilyMenuProfessionsTitle("Alpha", Professions()),
                                                    FamilyMenuProfessionsRows(Professions()), 0, true);
    Check("five professions fit on one page", page.pages == 1 && page.rows.size() == 5);
    Check("one page has no Previous or Next", !page.previous && !page.next);
    Check("the page has Back and Close", page.back && page.close);

    FamilyMenuPage const empty =
        FamilyMenuBuildPage(FamilyMenuProfessionsTitle("Alpha", {}), FamilyMenuProfessionsRows({}), 0, true);
    Check("a member with no professions shows one row", empty.rows.size() == 1);
    Check("that row is the nothing-here row",
          !empty.rows.empty() && empty.rows[0].text.find("othing here") != std::string::npos);
    Check("the empty page still has Back", empty.back);

    std::vector<FamilyProfession> const onlyUnnamed = {Profession(999, "", PROFESSION, 1, 75, 0)};
    Check("a member whose only profession has no name shows nothing here",
          FamilyMenuProfessionsRows(onlyUnnamed).empty());
}

void Choice()
{
    Check("the Professions section has its own number",
          static_cast<std::uint32_t>(FamilyMenuSection::Professions) == SECTION_PROFESSIONS);
    Check("the Professions section is known", FamilyMenuSectionKnown(SECTION_PROFESSIONS));
    Check("a section past Professions is not known", !FamilyMenuSectionKnown(SECTION_PROFESSIONS + 1));
    std::uint32_t sender = 0;
    std::uint32_t action = 0;
    FamilyMenuChoice read;
    Check("a Professions page round-trips",
          FamilyMenuPack({42, FamilyMenuSection::Professions, 0, 1}, sender, action) &&
              FamilyMenuUnpack(sender, action, read) && read.member == 42 &&
              read.section == FamilyMenuSection::Professions && read.subKey == 0 && read.page == 1);
    Check("a Professions choice with no member is refused",
          !FamilyMenuPack({0, FamilyMenuSection::Professions, 0, 0}, sender, action));
}

void SectionList()
{
    std::vector<FamilyMenuRow> const sections = FamilyMenuSectionRows();
    std::size_t professions = sections.size();
    std::size_t recipes = sections.size();
    int listed = 0;
    for (std::size_t i = 0; i < sections.size(); ++i)
    {
        if (sections[i].key == SECTION_PROFESSIONS)
        {
            professions = i;
            ++listed;
            Check("the Professions entry reads Professions", sections[i].text == "Professions");
        }
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Recipes))
            recipes = i;
    }
    Check("Professions is listed once", listed == 1);
    Check("Professions comes right before Recipes", professions < sections.size() && recipes == professions + 1);
}

}  // namespace

int main()
{
    Rows();
    Title();
    Pages();
    Choice();
    SectionList();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("family menu professions: ok\n");
    return 0;
}
