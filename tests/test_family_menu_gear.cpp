/*
 * The family menu's Gear section (#1894, spec #1890).
 *
 * Checks what the viewer would see: every equipment slot named from the
 * fixed table, rows in slot order, the durability as current over maximum,
 * a broken item marked, an empty slot listed as empty, and the section's
 * place in each member's section list.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_family_menu.h"

#include <cstdint>
#include <cstdio>
#include <set>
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

std::size_t Characters(std::string const& text)
{
    std::size_t n = 0;
    for (unsigned char c : text)
        if ((c & 0xC0) != 0x80)
            ++n;
    return n;
}

bool EndsWith(std::string const& text, std::string const& tail)
{
    return text.size() >= tail.size() && text.compare(text.size() - tail.size(), tail.size(), tail) == 0;
}

FamilyGearSlot Worn(std::uint32_t slot, std::string const& name, std::uint32_t durability, std::uint32_t maximum,
                    std::uint32_t quality = 2)
{
    FamilyGearSlot gear;
    gear.slot = slot;
    gear.equipped = true;
    gear.name = name;
    gear.durability = durability;
    gear.maxDurability = maximum;
    gear.quality = quality;
    return gear;
}

FamilyGearSlot Empty(std::uint32_t slot)
{
    FamilyGearSlot gear;
    gear.slot = slot;
    return gear;
}

void SlotNames()
{
    Check("the table covers the core's 19 equipment slots", FAMILY_MENU_EQUIPMENT_SLOTS == 19);
    std::set<std::string> seen;
    for (std::uint32_t slot = 0; slot < FAMILY_MENU_EQUIPMENT_SLOTS; ++slot)
    {
        std::string const name = FamilyMenuSlotName(slot);
        if (name.empty())
        {
            std::printf("FAIL equipment slot %u has no name\n", slot);
            ++failures;
        }
        seen.insert(name);
    }
    Check("every slot has its own name", seen.size() == FAMILY_MENU_EQUIPMENT_SLOTS);
    Check("slot 0 is the head", FamilyMenuSlotName(0) == "Head");
    Check("slot 4 is the chest", FamilyMenuSlotName(4) == "Chest");
    Check("slot 15 is the main hand", FamilyMenuSlotName(15) == "Main hand");
    Check("slot 17 is the ranged slot", FamilyMenuSlotName(17) == "Ranged");
    Check("slot 18 is the tabard", FamilyMenuSlotName(18) == "Tabard");
    Check("a slot past the table has no name", FamilyMenuSlotName(19).empty());
}

void RowText()
{
    Check("a worn item shows its slot, name and durability",
          FamilyMenuGearRow(Worn(0, "Lionheart Helm", 80, 100)).text == "Head: Lionheart Helm 80/100");
    Check("an item with no durability shows none", FamilyMenuGearRow(Worn(1, "Onyxia Tooth Pendant", 0, 0)).text ==
                                                       "Neck: Onyxia Tooth Pendant");
    Check("an empty slot is listed as empty", FamilyMenuGearRow(Empty(16)).text == "Off hand: empty");
    Check("an empty slot is a plain row with no quality", FamilyMenuGearRow(Empty(16)).tag == 0 &&
                                                              FamilyMenuGearRow(Empty(16)).key == 0);
    Check("a row's quality is its tag", FamilyMenuGearRow(Worn(4, "Robe", 50, 80, 4)).tag == 4);

    FamilyMenuRow const broken = FamilyMenuGearRow(Worn(4, "Robes of the Exalted", 0, 80));
    Check("a broken item is marked", broken.text == "Chest: Robes of the Exalted 0/80 (broken)");
    Check("durability 0 of a nonzero maximum is broken", FamilyGearBroken(Worn(4, "Robe", 0, 80)));
    Check("durability above 0 is not broken", !FamilyGearBroken(Worn(4, "Robe", 1, 80)));
    Check("an item with no maximum durability is never broken", !FamilyGearBroken(Worn(1, "Pendant", 0, 0)));
    Check("an empty slot is not broken", !FamilyGearBroken(Empty(4)));
    Check("an unbroken row carries no mark",
          FamilyMenuGearRow(Worn(4, "Robe", 1, 80)).text.find("broken") == std::string::npos);

    std::string const longName(FAMILY_MENU_ROW_WIDTH, 'e');
    FamilyMenuRow const cut = FamilyMenuGearRow(Worn(15, longName, 0, 105));
    Check("a long broken item keeps its slot", cut.text.rfind("Main hand: ", 0) == 0);
    Check("a long broken item keeps its durability and mark", EndsWith(cut.text, "... 0/105 (broken)"));
    Check("a long item fits the width", Characters(cut.text) == FAMILY_MENU_ROW_WIDTH);
}

void Ordering()
{
    std::vector<FamilyGearSlot> slots{Worn(15, "Sword", 90, 90), Empty(0), Worn(4, "Robe", 0, 80), Empty(18)};
    std::vector<FamilyMenuRow> const rows = FamilyMenuGearRows(slots);
    Check("every read slot gets a row", rows.size() == 4);
    Check("rows come in slot order", rows.size() == 4 && rows[0].text == "Head: empty" &&
                                         rows[1].text == "Chest: Robe 0/80 (broken)" &&
                                         rows[2].text == "Main hand: Sword 90/90" && rows[3].text == "Tabard: empty");

    std::vector<FamilyGearSlot> stray{Worn(19, "Bag", 0, 0), Empty(2)};
    std::vector<FamilyMenuRow> const kept = FamilyMenuGearRows(stray);
    Check("a slot past the table is dropped", kept.size() == 1 && kept[0].text == "Shoulders: empty");

    std::vector<FamilyGearSlot> all;
    for (std::uint32_t slot = FAMILY_MENU_EQUIPMENT_SLOTS; slot-- > 0;)
        all.push_back(Empty(slot));
    std::vector<FamilyMenuRow> const naked = FamilyMenuGearRows(all);
    Check("a member with nothing worn still lists all 19 slots as empty",
          naked.size() == FAMILY_MENU_EQUIPMENT_SLOTS && naked.front().text == "Head: empty" &&
              naked.back().text == "Tabard: empty");
    FamilyMenuPage const first = FamilyMenuBuildPage(FamilyMenuGearTitle("Alpha", all), naked, 0, true);
    FamilyMenuPage const second = FamilyMenuBuildPage(FamilyMenuGearTitle("Alpha", all), naked, 1, true);
    Check("19 slots page as 10 and 9", first.pages == 2 && first.rows.size() == 10 && second.rows.size() == 9);
    Check("the Gear header counts broken pieces", first.header == "Alpha's gear: 0 broken, page 1 of 2");
    Check("the Gear title counts each broken piece once", FamilyMenuGearTitle("Alpha", slots) == "Alpha's gear: 1 broken");

    FamilyMenuPage const none = FamilyMenuBuildPage(FamilyMenuGearTitle("Alpha", {}), FamilyMenuGearRows({}), 0, true);
    Check("no slots read gives the one nothing-here row",
          none.rows.size() == 1 && none.rows.front().text == FAMILY_MENU_NOTHING_HERE);
}

void SectionList()
{
    std::vector<FamilyMenuRow> const sections = FamilyMenuSectionRows();
    bool listed = false;
    for (FamilyMenuRow const& row : sections)
        if (row.text == "Gear" && row.key == static_cast<std::uint32_t>(FamilyMenuSection::Gear))
            listed = true;
    Check("Gear is in each member's section list", listed);

    std::uint32_t sender = 0;
    std::uint32_t action = 0;
    FamilyMenuChoice back;
    Check("a Gear page packs", FamilyMenuPack({42, FamilyMenuSection::Gear, 0, 1}, sender, action));
    Check("a Gear page unpacks to the same page", FamilyMenuUnpack(sender, action, back) && back.member == 42 &&
                                                       back.section == FamilyMenuSection::Gear && back.page == 1);
    Check("a Gear page with no member is rejected", !FamilyMenuPack({0, FamilyMenuSection::Gear, 0, 0}, sender, action));
}

}  // namespace

int main()
{
    SlotNames();
    RowText();
    Ordering();
    SectionList();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("PASS family menu gear section\n");
    return 0;
}
