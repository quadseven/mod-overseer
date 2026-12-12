/*
 * The family menu's Bank section (#1893, spec #1890).
 *
 * Checks what the viewer would see: the header's used and free slots counted
 * over the bank's main slots and bank bag slots and nothing else, the bank bag
 * slots bought out of seven, the rows with the main slots' items before the
 * bank bags' items, the same row text as Bags, paging like Bags, the "nothing
 * here" row for a member with no bank bags and an empty bank, and the
 * section's place in each member's section list.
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

FamilyBankSlot Holding(bool inBankBag, std::string const& name, std::uint32_t count = 1, std::uint32_t quality = 1)
{
    FamilyBankSlot slot;
    slot.inBankBag = inBankBag;
    slot.filled = true;
    slot.item = FamilyBagItem{name, count, quality};
    return slot;
}

FamilyBankSlot Empty(bool inBankBag)
{
    FamilyBankSlot slot;
    slot.inBankBag = inBankBag;
    return slot;
}

// A bank as the adapter reads it: every main slot, then each bank bag's slots.
std::vector<FamilyBankSlot> MainSlots(std::vector<FamilyBankSlot> filled)
{
    while (filled.size() < FAMILY_MENU_BANK_MAIN_SLOTS)
        filled.push_back(Empty(false));
    return filled;
}

void Header()
{
    Check("the bank has 28 main slots and 7 bank bag slots",
          FAMILY_MENU_BANK_MAIN_SLOTS == 28 && FAMILY_MENU_BANK_BAG_SLOTS == 7);

    // Three items in the main slots, two in a 16-slot bank bag, two bank bag
    // slots bought (one of them still empty).
    std::vector<FamilyBankSlot> slots =
        MainSlots({Holding(false, "Linen Cloth", 20), Empty(false), Holding(false, "Copper Ore", 5),
                   Holding(false, "Hearthstone")});
    for (unsigned i = 0; i < 16; ++i)
        slots.push_back(i < 2 ? Holding(true, "Silk Cloth", 10) : Empty(true));
    FamilyBankTally const tally = FamilyMenuBankCount(slots, 2);
    Check("the main slots are counted on their own", tally.mainUsed == 3 && tally.mainSlots == 28);
    Check("the bank bag slots are counted on their own", tally.bagUsed == 2 && tally.bagSlots == 16);
    Check("the bank bag slots bought are carried", tally.bagSlotsBought == 2);
    Check("the Bank header sums the bank's own slots and names the bag slots bought",
          FamilyMenuBankTitle("Alpha", tally) == "Alpha's bank: 5 used, 39 free, 2/7 bags");

    // The backpack is not the bank's: the Bags header of the same member reads
    // its own slots, and the Bank header does not move when the backpack fills.
    Check("the Bags header is a separate count", FamilyMenuBagsTitle("Alpha", 16, 16) == "Alpha's bags: 16 used, 0 free");
    Check("the Bank header does not read the backpack",
          FamilyMenuBankTitle("Alpha", FamilyMenuBankCount(slots, 2)) == "Alpha's bank: 5 used, 39 free, 2/7 bags");

    Check("a full bank shows 0 free",
          FamilyMenuBankTitle("Alpha", FamilyBankTally{28, 28, 0, 0, 0}) == "Alpha's bank: 28 used, 0 free, 0/7 bags");
    Check("bag slots bought never read past seven", FamilyMenuBankCount({}, 9).bagSlotsBought == 7);
    Check("a used count over the slots read shows 0 free",
          FamilyMenuBankTitle("Alpha", FamilyBankTally{30, 28, 0, 0, 7}) == "Alpha's bank: 30 used, 0 free, 7/7 bags");

    std::string const longest = FamilyMenuBankTitle("Abcdefghijkl", FamilyBankTally{28, 28, 40, 88, 7});
    Check("the header for a twelve-letter name and a large bank fits the row width uncut",
          longest == "Abcdefghijkl's bank: 68 used, 48 free, 7/7 bags" && longest.size() <= FAMILY_MENU_ROW_WIDTH &&
              FamilyMenuTruncate(longest) == longest);
}

void Rows()
{
    // Read order mixes a bank bag slot in among the main slots; the rows still
    // list every main slot's item first.
    std::vector<FamilyBankSlot> const slots = {Holding(false, "Linen Cloth", 20), Holding(true, "Silk Cloth", 10, 1),
                                               Empty(false), Holding(false, "Arcanite Reaper", 1, 4),
                                               Holding(true, "Mageweave Cloth", 1, 1), Empty(true)};
    std::vector<FamilyMenuRow> const rows = FamilyMenuBankRows(slots);
    Check("one row for each filled slot", rows.size() == 4);
    if (rows.size() == 4)
    {
        Check("the main slots come first, in the order read",
              rows[0].text == "Linen Cloth x20" && rows[1].text == "Arcanite Reaper");
        Check("then the bank bags, in the order read", rows[2].text == "Silk Cloth x10" && rows[3].text == "Mageweave Cloth");
        Check("the quality travels as the tag", rows[1].tag == 4 && rows[0].tag == 1);
        Check("a bank row is a plain row", rows[0].key == 0 && rows[3].key == 0);
        Check("a bank row reads as a Bags row", rows[0].text == FamilyMenuBagRow(FamilyBagItem{"Linen Cloth", 20, 1}).text);
    }

    FamilyBankSlot unnamed;
    unnamed.filled = true;
    std::vector<FamilyBankSlot> const odd = {unnamed, Holding(false, "Copper Ore")};
    Check("a slot whose item has no name is used but not listed",
          FamilyMenuBankRows(odd).size() == 1 && FamilyMenuBankCount(odd, 0).mainUsed == 2);

    std::string const longName(80, 'a');
    std::vector<FamilyMenuRow> const cut = FamilyMenuBankRows({Holding(false, longName, 12)});
    Check("a long name is cut and keeps its count",
          cut.size() == 1 && cut[0].text.size() == FAMILY_MENU_ROW_WIDTH &&
              cut[0].text.compare(cut[0].text.size() - 4, 4, " x12") == 0);
}

void Paging()
{
    std::vector<FamilyBankSlot> filled;
    for (unsigned i = 0; i < 12; ++i)
        filled.push_back(Holding(false, "Item " + std::to_string(i)));
    std::vector<FamilyBankSlot> slots = MainSlots(filled);
    for (unsigned i = 0; i < 4; ++i)
        slots.push_back(Holding(true, "Bag item " + std::to_string(i)));
    FamilyBankTally const tally = FamilyMenuBankCount(slots, 1);
    FamilyMenuPage const first = FamilyMenuBuildPage(FamilyMenuBankTitle("Alpha", tally), FamilyMenuBankRows(slots), 0, true);
    Check("sixteen items make two pages", first.pages == 2 && first.rows.size() == 10 && first.next && !first.previous);
    Check("the Bank header carries its counts and the page count",
          first.header == "Alpha's bank: 16 used, 16 free, 1/7 bags, page 1 of 2");
    FamilyMenuPage const second = FamilyMenuBuildPage(FamilyMenuBankTitle("Alpha", tally), FamilyMenuBankRows(slots), 1, true);
    Check("the second page holds the main slots' last two items, then the bank bags",
          second.rows.size() == 6 && second.rows[0].text == "Item 10" && second.rows[2].text == "Bag item 0" &&
              second.previous && !second.next && second.back && second.close);
}

void EmptyBank()
{
    std::vector<FamilyBankSlot> const slots = MainSlots({});
    FamilyBankTally const tally = FamilyMenuBankCount(slots, 0);
    Check("an empty bank with no bank bags has no rows", FamilyMenuBankRows(slots).empty());
    FamilyMenuPage const page = FamilyMenuBuildPage(FamilyMenuBankTitle("Alpha", tally), FamilyMenuBankRows(slots), 0, true);
    Check("an empty bank with no bank bags shows the nothing-here row",
          page.rows.size() == 1 && page.rows[0].text == FAMILY_MENU_NOTHING_HERE);
    Check("an empty bank's header reads 0 used and every main slot free",
          page.header == "Alpha's bank: 0 used, 28 free, 0/7 bags, page 1 of 1");
    Check("an empty bank is one page with Back and Close", page.pages == 1 && !page.next && !page.previous &&
                                                               page.back && page.close);
}

void SectionList()
{
    std::vector<FamilyMenuRow> const sections = FamilyMenuSectionRows();
    std::size_t bags = sections.size();
    std::size_t bank = sections.size();
    unsigned listed = 0;
    for (std::size_t i = 0; i < sections.size(); ++i)
    {
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Bags))
            bags = i;
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Bank))
        {
            bank = i;
            ++listed;
            Check("the Bank entry reads Bank", sections[i].text == "Bank");
        }
    }
    Check("Bank is listed once", listed == 1);
    Check("Bank comes right after Bags", bags < sections.size() && bank == bags + 1);

    std::uint32_t sender = 0;
    std::uint32_t action = 0;
    FamilyMenuChoice back;
    Check("a Bank page packs", FamilyMenuPack({42, FamilyMenuSection::Bank, 0, 3}, sender, action));
    Check("a Bank page unpacks to the same page", FamilyMenuUnpack(sender, action, back) && back.member == 42 &&
                                                      back.section == FamilyMenuSection::Bank && back.page == 3);
    Check("a Bank page with no member is rejected", !FamilyMenuPack({0, FamilyMenuSection::Bank, 0, 0}, sender, action));
}

}  // namespace

int main()
{
    Header();
    Rows();
    Paging();
    EmptyBank();
    SectionList();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("PASS family menu bank section\n");
    return 0;
}
