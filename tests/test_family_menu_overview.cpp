/*
 * The family menu's Overview section (#1892, spec #1890).
 *
 * Checks what the viewer would see: Overview first in each member's section
 * list, the nine rows in their fixed order on one page, money as gold, silver
 * and copper, experience as current over needed with "max level" at the cap,
 * "unknown" for a word the data has no name for, and the broken count taken
 * by the Gear section's own rule.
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

FamilyOverview Sample()
{
    FamilyOverview member;
    member.level = 42;
    member.classId = 1;
    member.raceId = 4;
    member.zone = "Stranglethorn Vale";
    member.money = 123456;
    member.health = 1500;
    member.maxHealth = 2000;
    member.experience = 1234;
    member.experienceNeeded = 56789;
    member.freeBagSlots = 7;
    member.brokenGear = 2;
    return member;
}

void Money()
{
    Check("12 gold 34 silver 56 copper", FamilyMenuMoneyText(123456) == "12g 34s 56c");
    Check("no money shows every unit at 0", FamilyMenuMoneyText(0) == "0g 0s 0c");
    Check("copper alone keeps gold and silver at 0", FamilyMenuMoneyText(5) == "0g 0s 5c");
    Check("one silver exactly", FamilyMenuMoneyText(100) == "0g 1s 0c");
    Check("one gold exactly", FamilyMenuMoneyText(10000) == "1g 0s 0c");
    Check("the core's money cap reads whole", FamilyMenuMoneyText(2147483647ull) == "214748g 36s 47c");
}

void Experience()
{
    Check("experience reads current over needed", FamilyMenuExperienceText(1234, 56789, false) == "1234 / 56789");
    Check("a fresh level reads 0 over needed", FamilyMenuExperienceText(0, 400, false) == "0 / 400");
    Check("the level cap reads max level", FamilyMenuExperienceText(0, 0, true) == "max level");
    Check("max level wins over a leftover count", FamilyMenuExperienceText(77, 1000, true) == "max level");
}

void Words()
{
    Check("race 1 is Human", FamilyMenuRaceWord(1) == "Human");
    Check("race 4 is Night Elf", FamilyMenuRaceWord(4) == "Night Elf");
    Check("race 10 is Blood Elf", FamilyMenuRaceWord(10) == "Blood Elf");
    Check("race 11 is Draenei", FamilyMenuRaceWord(11) == "Draenei");
    Check("race 9 has no playable race", FamilyMenuRaceWord(9).empty());
    Check("race 0 has no playable race", FamilyMenuRaceWord(0).empty());
}

void Rows()
{
    std::vector<FamilyMenuRow> const rows = FamilyMenuOverviewRows(Sample());
    std::vector<std::string> const want = {
        "Level 42",
        "Class: Warrior",
        "Race: Night Elf",
        "Zone: Stranglethorn Vale",
        "Money: 12g 34s 56c",
        "Health: 1500 / 2000",
        "Experience: 1234 / 56789",
        "Free bag slots: 7",
        "Broken gear: 2",
    };
    Check("the overview has nine rows", rows.size() == want.size());
    for (std::size_t i = 0; i < rows.size() && i < want.size(); ++i)
    {
        if (rows[i].text != want[i])
        {
            std::printf("FAIL overview row %zu reads '%s', not '%s'\n", i, rows[i].text.c_str(), want[i].c_str());
            ++failures;
        }
        if (rows[i].key != 0)
        {
            std::printf("FAIL overview row %zu opens something; every overview row is plain\n", i);
            ++failures;
        }
    }

    FamilyOverview capped = Sample();
    capped.level = 80;
    capped.maxLevel = true;
    std::vector<FamilyMenuRow> const cappedRows = FamilyMenuOverviewRows(capped);
    Check("a capped member's experience row reads max level",
          cappedRows.size() == 9 && cappedRows[6].text == "Experience: max level");

    FamilyOverview blank;
    std::vector<FamilyMenuRow> const blankRows = FamilyMenuOverviewRows(blank);
    Check("an empty reading still gives nine rows, never the nothing-here row", blankRows.size() == 9);
    Check("an unknown class reads unknown", blankRows.size() == 9 && blankRows[1].text == "Class: unknown");
    Check("an unknown race reads unknown", blankRows.size() == 9 && blankRows[2].text == "Race: unknown");
    Check("an unnamed zone reads unknown", blankRows.size() == 9 && blankRows[3].text == "Zone: unknown");
    Check("an empty purse reads 0g 0s 0c", blankRows.size() == 9 && blankRows[4].text == "Money: 0g 0s 0c");
}

void OnePage()
{
    FamilyMenuPage const page =
        FamilyMenuBuildPage(FamilyMenuOverviewTitle("Alpha"), FamilyMenuOverviewRows(Sample()), 0, true);
    Check("the overview header names the member and is one page", page.header == "Alpha's overview, page 1 of 1");
    Check("the overview fits one page", page.pages == 1 && page.rows.size() == 9);
    Check("one page has no Previous or Next", !page.previous && !page.next);
    Check("the overview has Back and Close", page.back && page.close);

    FamilyMenuPage const past = FamilyMenuBuildPage(FamilyMenuOverviewTitle("Alpha"), FamilyMenuOverviewRows(Sample()), 3, true);
    Check("a page past the end shows the overview itself", past.page == 0 && past.rows.size() == 9);
}

void BrokenCount()
{
    FamilyGearSlot chest;
    chest.slot = 4;
    chest.equipped = true;
    chest.durability = 0;
    chest.maxDurability = 80;
    FamilyGearSlot legs = chest;
    legs.slot = 6;
    legs.durability = 1;
    FamilyGearSlot ring;
    ring.slot = 10;
    ring.equipped = true;
    FamilyGearSlot hands = chest;
    hands.slot = 9;
    FamilyGearSlot stray = chest;
    stray.slot = FAMILY_MENU_EQUIPMENT_SLOTS;
    FamilyGearSlot empty;
    empty.slot = 0;
    std::vector<FamilyGearSlot> const slots = {chest, legs, ring, hands, stray, empty};
    Check("broken pieces are those at 0 of a nonzero maximum, inside the slot table",
          FamilyMenuBrokenGearCount(slots) == 2);
    Check("the Gear header counts the same pieces", FamilyMenuGearTitle("Alpha", slots) == "Alpha's gear: 2 broken");
    Check("no slots read is 0 broken", FamilyMenuBrokenGearCount({}) == 0);
}

void SectionList()
{
    std::vector<FamilyMenuRow> const sections = FamilyMenuSectionRows();
    Check("Overview is first in each member's section list",
          !sections.empty() && sections.front().text == "Overview" &&
              sections.front().key == static_cast<std::uint32_t>(FamilyMenuSection::Overview));
    unsigned listed = 0;
    for (FamilyMenuRow const& row : sections)
        if (row.key == static_cast<std::uint32_t>(FamilyMenuSection::Overview))
            ++listed;
    Check("Overview is listed once", listed == 1);

    std::uint32_t sender = 0;
    std::uint32_t action = 0;
    FamilyMenuChoice back;
    Check("an Overview page packs", FamilyMenuPack({42, FamilyMenuSection::Overview, 0, 0}, sender, action));
    Check("an Overview page unpacks to the same page", FamilyMenuUnpack(sender, action, back) && back.member == 42 &&
                                                           back.section == FamilyMenuSection::Overview && back.page == 0);
    Check("an Overview page with no member is rejected",
          !FamilyMenuPack({0, FamilyMenuSection::Overview, 0, 0}, sender, action));
}

}  // namespace

int main()
{
    Money();
    Experience();
    Words();
    Rows();
    OnePage();
    BrokenCount();
    SectionList();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("PASS family menu overview section\n");
    return 0;
}
