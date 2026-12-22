#ifndef OVERSEER_FAMILY_MENU_H
#define OVERSEER_FAMILY_MENU_H

// THE FAMILY MENU'S PAGE MODEL (#1891, spec #1890).
//
// A seated player types `.family` and a gossip window opens on the player's
// own character, listing the family members of the player's guild. Choosing a
// member shows its sections, and choosing a section shows one page of
// read-only rows. Every section is a producer of plain fact rows feeding this
// one model, so pagination, truncation, navigation and the encoding of a
// choice into the gossip integers are tested once, here, with no worldserver.
//
// No per-viewer state is kept anywhere. A choice travels in the two integers
// the gossip window hands back: the target's GUID low counter in `sender`,
// and the section, a sub-key and the page packed into `action`. Unpack
// rejects anything that could not have been packed, so a stale or forged
// choice is refused rather than read as some other page.
//
// No AzerothCore include. tests/test_family_menu_page.cpp compiles this with
// src/overseer_decisions.cpp and nothing else.

#include "overseer_decisions.h"

#include <algorithm>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace OverseerDecisions
{

// The menu id the window is sent with. The core accepts a choice on a player's
// own gossip window only when the client echoes the menu id the window was
// sent with, and the select hook answers only this id.
constexpr std::uint32_t FAMILY_MENU_GOSSIP_ID = 1890001;

// Ten rows a page. A gossip window holds at most 32 options; a page adds a
// header and at most four navigation options, so it never comes near that.
constexpr std::uint32_t FAMILY_MENU_PAGE_SIZE = 10;

// Row text is cut to this many characters, the marker included, so a long
// item or recipe name keeps the window readable.
constexpr std::size_t FAMILY_MENU_ROW_WIDTH = 48;
constexpr char FAMILY_MENU_TRUNCATION_MARKER[] = "...";
constexpr char FAMILY_MENU_NOTHING_HERE[] = "Nothing here.";

// The field widths of the packed action: 8 bits of section, 12 of sub-key and
// 12 of page.
constexpr std::uint32_t FAMILY_MENU_MAX_SUB_KEY = 0xFFF;
constexpr std::uint32_t FAMILY_MENU_MAX_PAGE = 0xFFF;

enum class FamilyMenuSection : std::uint8_t
{
    Members = 1,   // the member list; carries no member
    Sections = 2,  // one member's section list
    Bags = 3,      // one member's backpack and equipped bags
    Gear = 4,      // one member's equipped slots
    Overview = 5,  // one member's summary page
    Bank = 6,      // one member's bank and bank bags
    Skills = 7,    // one member's skills
    Talents = 8,   // one member's talent trees and learned talents
    Quests = 9,    // one member's quest log
    Recipes = 10,  // one member's professions and their known recipes
    Professions = 11,  // one member's professions with their skill and recipe counts
    Close = 255,   // dismiss the window
};

// One choice in the menu. Pages count from 0; the header shows page + 1.
struct FamilyMenuChoice
{
    std::uint32_t member{0};
    FamilyMenuSection section{FamilyMenuSection::Members};
    std::uint32_t subKey{0};
    std::uint32_t page{0};
};

inline bool FamilyMenuSectionKnown(std::uint32_t value)
{
    switch (value)
    {
        case static_cast<std::uint32_t>(FamilyMenuSection::Members):
        case static_cast<std::uint32_t>(FamilyMenuSection::Sections):
        case static_cast<std::uint32_t>(FamilyMenuSection::Bags):
        case static_cast<std::uint32_t>(FamilyMenuSection::Gear):
        case static_cast<std::uint32_t>(FamilyMenuSection::Overview):
        case static_cast<std::uint32_t>(FamilyMenuSection::Bank):
        case static_cast<std::uint32_t>(FamilyMenuSection::Skills):
        case static_cast<std::uint32_t>(FamilyMenuSection::Talents):
        case static_cast<std::uint32_t>(FamilyMenuSection::Quests):
        case static_cast<std::uint32_t>(FamilyMenuSection::Recipes):
        case static_cast<std::uint32_t>(FamilyMenuSection::Professions):
        case static_cast<std::uint32_t>(FamilyMenuSection::Close):
            return true;
        default:
            return false;
    }
}

// Whether a choice is one the menu can produce: a known section, the sub-key
// and page inside their fields, the member list with no member, a member's
// pages with one, and Close with nothing else.
inline bool FamilyMenuChoiceValid(FamilyMenuChoice const& choice)
{
    if (!FamilyMenuSectionKnown(static_cast<std::uint32_t>(choice.section)))
        return false;
    if (choice.subKey > FAMILY_MENU_MAX_SUB_KEY || choice.page > FAMILY_MENU_MAX_PAGE)
        return false;
    switch (choice.section)
    {
        case FamilyMenuSection::Members:
            return choice.member == 0 && choice.subKey == 0;
        case FamilyMenuSection::Close:
            return choice.member == 0 && choice.subKey == 0 && choice.page == 0;
        default:
            return choice.member != 0;
    }
}

// Packs a choice into the gossip sender and action. Returns false, and leaves
// both untouched, for a choice that is out of range; nothing is wrapped.
inline bool FamilyMenuPack(FamilyMenuChoice const& choice, std::uint32_t& sender, std::uint32_t& action)
{
    if (!FamilyMenuChoiceValid(choice))
        return false;
    sender = choice.member;
    action = (static_cast<std::uint32_t>(choice.section) << 24) | (choice.subKey << 12) | choice.page;
    return true;
}

// Reads a choice back from the gossip sender and action. Returns false for any
// pair FamilyMenuPack could not have produced.
inline bool FamilyMenuUnpack(std::uint32_t sender, std::uint32_t action, FamilyMenuChoice& choice)
{
    std::uint32_t const section = action >> 24;
    if (!FamilyMenuSectionKnown(section))
        return false;
    FamilyMenuChoice read;
    read.member = sender;
    read.section = static_cast<FamilyMenuSection>(section);
    read.subKey = (action >> 12) & FAMILY_MENU_MAX_SUB_KEY;
    read.page = action & FAMILY_MENU_MAX_PAGE;
    if (!FamilyMenuChoiceValid(read))
        return false;
    choice = read;
    return true;
}

// One fact row. `tag` is the row's quality or band, for the adapter to colour
// by. `key` is what choosing the row opens: a member's GUID low counter on the
// member list, a section number on the section list, and 0 for a plain row,
// which re-shows the same page.
struct FamilyMenuRow
{
    std::string text;
    std::uint32_t tag{0};
    std::uint32_t key{0};
};

// How a page colours its rows: plain, by item quality (Bags, Bank, Gear), or
// by a recipe's difficulty band (Recipes).
enum class FamilyMenuColour : std::uint8_t
{
    Plain,
    Quality,
    Band,
};

struct FamilyMenuPage
{
    std::string header;
    std::vector<FamilyMenuRow> rows;
    std::uint32_t page{0};
    std::uint32_t pages{1};
    bool previous{false};
    bool next{false};
    bool back{false};
    bool close{true};
};

// Cuts text to `width` characters, counting a multi-byte UTF-8 character once
// and never splitting one, with the marker as the last characters of a text
// that was cut.
inline std::string FamilyMenuTruncate(std::string const& text, std::size_t width = FAMILY_MENU_ROW_WIDTH)
{
    auto isContinuation = [](unsigned char c) { return (c & 0xC0) == 0x80; };
    std::size_t characters = 0;
    for (unsigned char c : text)
        if (!isContinuation(c))
            ++characters;
    if (characters <= width)
        return text;

    std::string const marker = FAMILY_MENU_TRUNCATION_MARKER;
    std::size_t const keep = width > marker.size() ? width - marker.size() : 0;
    std::size_t kept = 0;
    std::size_t cut = 0;
    while (cut < text.size())
    {
        if (!isContinuation(static_cast<unsigned char>(text[cut])))
        {
            if (kept == keep)
                break;
            ++kept;
        }
        ++cut;
    }
    std::string out = text.substr(0, cut);
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out + marker;
}

// One page of fact rows. A page past the end is shown as the last page, an
// empty list as one "nothing here" row, and Previous and Next appear only when
// they lead to another page. Back appears when the caller has somewhere to go
// back to; Close always appears.
inline FamilyMenuPage FamilyMenuBuildPage(std::string const& title, std::vector<FamilyMenuRow> const& facts,
                                          std::uint32_t page, bool hasBack,
                                          std::uint32_t pageSize = FAMILY_MENU_PAGE_SIZE)
{
    if (pageSize == 0)
        pageSize = 1;
    FamilyMenuPage out;
    std::size_t const count = facts.size();
    std::size_t pages = count == 0 ? 1 : (count + pageSize - 1) / pageSize;
    // The page must fit its field; rows past the last packable page are not shown.
    if (pages > static_cast<std::size_t>(FAMILY_MENU_MAX_PAGE) + 1)
        pages = static_cast<std::size_t>(FAMILY_MENU_MAX_PAGE) + 1;
    out.pages = static_cast<std::uint32_t>(pages);
    out.page = page >= out.pages ? out.pages - 1 : page;
    out.previous = out.page > 0;
    out.next = out.page + 1 < out.pages;
    out.back = hasBack;
    out.close = true;
    out.header = FamilyMenuTruncate(title) + ", page " + std::to_string(out.page + 1) + " of " +
                 std::to_string(out.pages);

    if (count == 0)
    {
        out.rows.push_back(FamilyMenuRow{FAMILY_MENU_NOTHING_HERE, 0, 0});
        return out;
    }
    std::size_t const first = static_cast<std::size_t>(out.page) * pageSize;
    for (std::size_t i = first; i < count && i < first + pageSize; ++i)
    {
        FamilyMenuRow row = facts[i];
        row.text = FamilyMenuTruncate(row.text);
        out.rows.push_back(row);
    }
    return out;
}

// One member on the member list: name, level and class. Choosing it opens the
// member's section list.
struct FamilyMenuMember
{
    std::uint32_t guid{0};
    std::string name;
    unsigned level{0};
    int classId{0};
};

inline std::string FamilyMenuMemberText(std::string const& name, unsigned level, int classId)
{
    std::string text = name + ", level " + std::to_string(level);
    std::string const word = ClassWord(classId);
    if (!word.empty())
        text += " " + word;
    return text;
}

inline FamilyMenuRow FamilyMenuMemberRow(FamilyMenuMember const& member)
{
    return FamilyMenuRow{FamilyMenuMemberText(member.name, member.level, member.classId), 0, member.guid};
}

// The sections this build offers, in order. Each later section adds one entry
// here and one fact producer in the adapter.
inline std::vector<FamilyMenuRow> FamilyMenuSectionRows()
{
    return {
        FamilyMenuRow{"Overview", 0, static_cast<std::uint32_t>(FamilyMenuSection::Overview)},
        FamilyMenuRow{"Skills", 0, static_cast<std::uint32_t>(FamilyMenuSection::Skills)},
        FamilyMenuRow{"Bags", 0, static_cast<std::uint32_t>(FamilyMenuSection::Bags)},
        FamilyMenuRow{"Bank", 0, static_cast<std::uint32_t>(FamilyMenuSection::Bank)},
        FamilyMenuRow{"Gear", 0, static_cast<std::uint32_t>(FamilyMenuSection::Gear)},
        FamilyMenuRow{"Talents", 0, static_cast<std::uint32_t>(FamilyMenuSection::Talents)},
        FamilyMenuRow{"Quests", 0, static_cast<std::uint32_t>(FamilyMenuSection::Quests)},
        FamilyMenuRow{"Professions", 0, static_cast<std::uint32_t>(FamilyMenuSection::Professions)},
        FamilyMenuRow{"Recipes", 0, static_cast<std::uint32_t>(FamilyMenuSection::Recipes)},
    };
}

// One quest in a member's log, as the adapter reads it. `status` is the
// core's quest status; the row is coloured by it.
struct FamilyMenuQuest
{
    std::string name;
    unsigned level{0};
    std::uint32_t status{0};
};

// A quest row: "level N Name", coloured by status, re-showing the page.
inline FamilyMenuRow FamilyMenuQuestRow(FamilyMenuQuest const& quest)
{
    std::string text = "level " + std::to_string(quest.level) + " " + quest.name;
    return FamilyMenuRow{FamilyMenuTruncate(text), quest.status, 0};
}

// The quests title: whose log and how many quests.
inline std::string FamilyMenuQuestsTitle(std::string const& member, unsigned count)
{
    return member + "'s quests: " + std::to_string(count);
}

// Quests first when complete, then by level, both ascending.
inline std::vector<FamilyMenuQuest> FamilyMenuQuestOrder(std::vector<FamilyMenuQuest> quests)
{
    std::sort(quests.begin(), quests.end(), [](FamilyMenuQuest const& a, FamilyMenuQuest const& b)
    {
        bool const aDone = a.status == 1;
        bool const bDone = b.status == 1;
        if (aDone != bDone)
            return aDone;
        return a.level < b.level;
    });
    return quests;
}

// One item in a member's bags, as the adapter reads it.
struct FamilyBagItem
{
    std::string name;
    std::uint32_t count{1};
    std::uint32_t quality{0};
};

// The Bags title: whose bags, and how many slots are used and free.
inline std::string FamilyMenuBagsTitle(std::string const& member, unsigned used, unsigned slots)
{
    unsigned const freeSlots = slots > used ? slots - used : 0;
    return member + "'s bags: " + std::to_string(used) + " used, " + std::to_string(freeSlots) + " free";
}

// One Bags row: the item name, its stack count only when there is more than
// one, and its quality as the tag. The count is kept when a long name is cut.
inline FamilyMenuRow FamilyMenuBagRow(FamilyBagItem const& item)
{
    std::string const suffix = item.count > 1 ? " x" + std::to_string(item.count) : std::string();
    std::size_t const room = FAMILY_MENU_ROW_WIDTH > suffix.size() ? FAMILY_MENU_ROW_WIDTH - suffix.size() : 0;
    return FamilyMenuRow{FamilyMenuTruncate(item.name, room) + suffix, item.quality, 0};
}

// THE GEAR SECTION (#1894). One row per equipment slot, in the core's slot
// order: the slot's name, the item and its durability as current over
// maximum, with a broken item marked. An empty slot is listed as empty, so a
// missing piece shows.

// The core's equipment slots, 0 to 18, named in slot order.
constexpr std::uint32_t FAMILY_MENU_EQUIPMENT_SLOTS = 19;
constexpr char const* FAMILY_MENU_SLOT_NAMES[FAMILY_MENU_EQUIPMENT_SLOTS] = {
    "Head",     "Neck",      "Shoulders", "Shirt",     "Chest",     "Waist",     "Legs",
    "Feet",     "Wrists",    "Hands",     "Finger 1",  "Finger 2",  "Trinket 1", "Trinket 2",
    "Back",     "Main hand", "Off hand",  "Ranged",    "Tabard",
};
constexpr char FAMILY_MENU_EMPTY_SLOT[] = "empty";
constexpr char FAMILY_MENU_BROKEN_MARK[] = " (broken)";

// A slot's name, or an empty string for a slot past the table.
inline std::string FamilyMenuSlotName(std::uint32_t slot)
{
    return slot < FAMILY_MENU_EQUIPMENT_SLOTS ? FAMILY_MENU_SLOT_NAMES[slot] : "";
}

// One equipment slot as the adapter reads it. An item with no maximum
// durability (a ring, a trinket) has none to show.
struct FamilyGearSlot
{
    std::uint32_t slot{0};
    bool equipped{false};
    std::string name;
    std::uint32_t durability{0};
    std::uint32_t maxDurability{0};
    std::uint32_t quality{0};
};

// Broken: durability 0 of a nonzero maximum, which is when the core stops the
// item's stats.
inline bool FamilyGearBroken(FamilyGearSlot const& slot)
{
    return slot.equipped && slot.maxDurability > 0 && slot.durability == 0;
}

// One Gear row. The slot name and the durability are kept when a long item
// name is cut.
inline FamilyMenuRow FamilyMenuGearRow(FamilyGearSlot const& slot)
{
    std::string const prefix = FamilyMenuSlotName(slot.slot) + ": ";
    if (!slot.equipped)
        return FamilyMenuRow{prefix + FAMILY_MENU_EMPTY_SLOT, 0, 0};
    std::string suffix;
    if (slot.maxDurability > 0)
        suffix = " " + std::to_string(slot.durability) + "/" + std::to_string(slot.maxDurability);
    if (FamilyGearBroken(slot))
        suffix += FAMILY_MENU_BROKEN_MARK;
    std::size_t const taken = prefix.size() + suffix.size();
    std::size_t const room = FAMILY_MENU_ROW_WIDTH > taken ? FAMILY_MENU_ROW_WIDTH - taken : 0;
    return FamilyMenuRow{prefix + FamilyMenuTruncate(slot.name, room) + suffix, slot.quality, 0};
}

// The Gear rows in slot order, whatever order the slots were read in. A slot
// past the table is dropped rather than shown without a name.
inline std::vector<FamilyMenuRow> FamilyMenuGearRows(std::vector<FamilyGearSlot> slots)
{
    std::stable_sort(slots.begin(), slots.end(),
                     [](FamilyGearSlot const& a, FamilyGearSlot const& b) { return a.slot < b.slot; });
    std::vector<FamilyMenuRow> rows;
    for (FamilyGearSlot const& slot : slots)
        if (slot.slot < FAMILY_MENU_EQUIPMENT_SLOTS)
            rows.push_back(FamilyMenuGearRow(slot));
    return rows;
}

// The broken pieces among a member's equipment slots. The Overview counts
// them with this too, so the two sections agree.
inline unsigned FamilyMenuBrokenGearCount(std::vector<FamilyGearSlot> const& slots)
{
    unsigned broken = 0;
    for (FamilyGearSlot const& slot : slots)
        if (slot.slot < FAMILY_MENU_EQUIPMENT_SLOTS && FamilyGearBroken(slot))
            ++broken;
    return broken;
}

// The Gear title: whose gear, and how many pieces are broken.
inline std::string FamilyMenuGearTitle(std::string const& member, std::vector<FamilyGearSlot> const& slots)
{
    return member + "'s gear: " + std::to_string(FamilyMenuBrokenGearCount(slots)) + " broken";
}

// THE OVERVIEW SECTION (#1892). One page that sums a member up: level, class,
// race, zone, money, health, experience toward the next level, free bag slots
// and broken equipped items. Free slots are counted the way the Bags header
// counts them and broken items the way the Gear section marks them, so the
// three never disagree.
struct FamilyOverview
{
    unsigned level{0};
    int classId{0};
    int raceId{0};
    std::string zone;
    std::uint64_t money{0};  // in copper
    std::uint32_t health{0};
    std::uint32_t maxHealth{0};
    std::uint32_t experience{0};
    std::uint32_t experienceNeeded{0};
    bool maxLevel{false};
    unsigned freeBagSlots{0};
    unsigned brokenGear{0};
};

constexpr char FAMILY_MENU_UNKNOWN[] = "unknown";
constexpr char FAMILY_MENU_MAX_LEVEL[] = "max level";

// The playable races of the core, by race id. An id with no playable race
// gives an empty string.
inline std::string FamilyMenuRaceWord(int raceId)
{
    switch (raceId)
    {
        case 1: return "Human";
        case 2: return "Orc";
        case 3: return "Dwarf";
        case 4: return "Night Elf";
        case 5: return "Undead";
        case 6: return "Tauren";
        case 7: return "Gnome";
        case 8: return "Troll";
        case 10: return "Blood Elf";
        case 11: return "Draenei";
        default: return "";
    }
}

// Money in copper as gold, silver and copper, every unit shown: 123456 is
// "12g 34s 56c" and 5 is "0g 0s 5c".
inline std::string FamilyMenuMoneyText(std::uint64_t copper)
{
    return std::to_string(copper / 10000) + "g " + std::to_string((copper / 100) % 100) + "s " +
           std::to_string(copper % 100) + "c";
}

// Experience as current over needed, or "max level" at the level cap, where
// the core stops counting experience.
inline std::string FamilyMenuExperienceText(std::uint32_t current, std::uint32_t needed, bool maxLevel)
{
    if (maxLevel)
        return FAMILY_MENU_MAX_LEVEL;
    return std::to_string(current) + " / " + std::to_string(needed);
}

// The Overview rows, always in this order and always nine of them, so the
// section is one page. A word the member's data has no name for reads
// "unknown" rather than leaving a blank.
inline std::vector<FamilyMenuRow> FamilyMenuOverviewRows(FamilyOverview const& member)
{
    auto known = [](std::string const& word) { return word.empty() ? std::string(FAMILY_MENU_UNKNOWN) : word; };
    return {
        FamilyMenuRow{"Level " + std::to_string(member.level), 0, 0},
        FamilyMenuRow{"Class: " + known(ClassWord(member.classId)), 0, 0},
        FamilyMenuRow{"Race: " + known(FamilyMenuRaceWord(member.raceId)), 0, 0},
        FamilyMenuRow{"Zone: " + known(member.zone), 0, 0},
        FamilyMenuRow{"Money: " + FamilyMenuMoneyText(member.money), 0, 0},
        FamilyMenuRow{"Health: " + std::to_string(member.health) + " / " + std::to_string(member.maxHealth), 0, 0},
        FamilyMenuRow{"Experience: " +
                          FamilyMenuExperienceText(member.experience, member.experienceNeeded, member.maxLevel),
                      0, 0},
        FamilyMenuRow{"Free bag slots: " + std::to_string(member.freeBagSlots), 0, 0},
        FamilyMenuRow{"Broken gear: " + std::to_string(member.brokenGear), 0, 0},
    };
}

inline std::string FamilyMenuOverviewTitle(std::string const& member)
{
    return member + "'s overview";
}

// THE SKILLS SECTION (#1895). Every skill the member knows with its current
// and maximum value: weapon skills first, then the secondary skills, then the
// rest, each group by name. Professions are among the rest; the Professions
// section stays the detailed view of them.

// The core's skill line categories the grouping reads.
constexpr int FAMILY_MENU_SKILL_CATEGORY_WEAPON = 6;
constexpr int FAMILY_MENU_SKILL_CATEGORY_SECONDARY = 9;

// One skill as the adapter reads it: its line id, its name, its category and
// its values. A skill with no name is not listed.
struct FamilySkill
{
    std::uint32_t id{0};
    std::string name;
    int category{0};
    std::uint32_t value{0};
    std::uint32_t maxValue{0};
};

// The group a skill is listed in: 0 for weapons, 1 for secondary skills, 2
// for the rest.
inline int FamilyMenuSkillGroup(int category)
{
    if (category == FAMILY_MENU_SKILL_CATEGORY_WEAPON)
        return 0;
    if (category == FAMILY_MENU_SKILL_CATEGORY_SECONDARY)
        return 1;
    return 2;
}

// One Skills row: the name, then its value over its maximum. The values are
// kept when a long name is cut.
inline FamilyMenuRow FamilyMenuSkillRow(FamilySkill const& skill)
{
    std::string const suffix = " " + std::to_string(skill.value) + " / " + std::to_string(skill.maxValue);
    std::size_t const room = FAMILY_MENU_ROW_WIDTH > suffix.size() ? FAMILY_MENU_ROW_WIDTH - suffix.size() : 0;
    return FamilyMenuRow{FamilyMenuTruncate(skill.name, room) + suffix, 0, 0};
}

// The Skills rows in their order: by group, then by name, then by line id so
// two lines of one name always read the same way.
inline std::vector<FamilyMenuRow> FamilyMenuSkillRows(std::vector<FamilySkill> skills)
{
    skills.erase(std::remove_if(skills.begin(), skills.end(), [](FamilySkill const& skill) { return skill.name.empty(); }),
                 skills.end());
    std::sort(skills.begin(), skills.end(), [](FamilySkill const& a, FamilySkill const& b)
    {
        int const groupA = FamilyMenuSkillGroup(a.category);
        int const groupB = FamilyMenuSkillGroup(b.category);
        if (groupA != groupB)
            return groupA < groupB;
        if (a.name != b.name)
            return a.name < b.name;
        return a.id < b.id;
    });
    std::vector<FamilyMenuRow> rows;
    for (FamilySkill const& skill : skills)
        rows.push_back(FamilyMenuSkillRow(skill));
    return rows;
}

inline std::string FamilyMenuSkillsTitle(std::string const& member, std::size_t listed)
{
    return member + "'s skills: " + std::to_string(listed) + " known";
}

// THE TALENTS SECTION (#1899). The points spent in each of the member's three
// trees by tree name, which tree is the main one and the unspent points, then
// every talent learned with its rank, paged. Points are counted the way the
// talent probe (ProbeTalents in the adapter) counts them: every rank the
// member holds adds its rank number. The main tree is the one with the most
// points, the lowest tree first on a tie, as the probe picks it, so the menu
// and the probe agree. A member with no point spent has no main tree.

constexpr std::uint32_t FAMILY_MENU_TALENT_TREES = 3;
constexpr int FAMILY_MENU_NO_TREE = -1;
constexpr char FAMILY_MENU_NO_MAIN_TREE[] = "none";
constexpr char FAMILY_MENU_NO_TALENTS[] = "No talents learned.";

// One talent of the member's class as the adapter reads it: its id, its tree
// (0, 1 or 2) and place in the tree, its name, the ranks the member holds (bit
// r set for rank r + 1) and how many ranks it has.
struct FamilyTalent
{
    std::uint32_t id{0};
    std::uint32_t tree{0};
    std::uint32_t row{0};
    std::uint32_t column{0};
    std::string name;
    std::uint32_t heldRanks{0};
    std::uint32_t maxRank{0};
};

// The highest rank the member holds of a talent, 0 when it holds none.
inline std::uint32_t FamilyMenuTalentRank(FamilyTalent const& talent)
{
    std::uint32_t rank = 0;
    for (std::uint32_t bit = 0; bit < 32; ++bit)
        if (talent.heldRanks & (1u << bit))
            rank = bit + 1;
    return rank;
}

// The points a talent adds to its tree, as the probe counts them: the rank
// number of every rank held.
inline std::uint32_t FamilyMenuTalentPoints(FamilyTalent const& talent)
{
    std::uint32_t points = 0;
    for (std::uint32_t bit = 0; bit < 32; ++bit)
        if (talent.heldRanks & (1u << bit))
            points += bit + 1;
    return points;
}

struct FamilyTalentTotals
{
    std::uint32_t points[FAMILY_MENU_TALENT_TREES]{0, 0, 0};
    std::uint32_t spent{0};
    int mainTree{FAMILY_MENU_NO_TREE};
};

// Points per tree and the main tree. A talent outside the three trees is not
// counted, as the probe skips it.
inline FamilyTalentTotals FamilyMenuTalentTotals(std::vector<FamilyTalent> const& talents)
{
    FamilyTalentTotals totals;
    for (FamilyTalent const& talent : talents)
        if (talent.tree < FAMILY_MENU_TALENT_TREES)
            totals.points[talent.tree] += FamilyMenuTalentPoints(talent);
    std::uint32_t best = 0;
    for (std::uint32_t tree = 0; tree < FAMILY_MENU_TALENT_TREES; ++tree)
    {
        totals.spent += totals.points[tree];
        if (totals.points[tree] > totals.points[best])
            best = tree;
    }
    if (totals.spent > 0)
        totals.mainTree = static_cast<int>(best);
    return totals;
}

// A tree's name for the member's class, or "Tree N" for a class this does not
// know.
inline std::string FamilyMenuTalentTreeWord(int classId, std::uint32_t tree)
{
    std::string const word = SpecTreeName(classId, static_cast<int>(tree));
    return word.empty() ? "Tree " + std::to_string(tree + 1) : word;
}

// One learned talent's row: the name, then its rank over its ranks. The ranks
// are kept when a long name is cut.
inline FamilyMenuRow FamilyMenuTalentRow(FamilyTalent const& talent)
{
    std::string const suffix =
        " " + std::to_string(FamilyMenuTalentRank(talent)) + " / " + std::to_string(talent.maxRank);
    std::size_t const room = FAMILY_MENU_ROW_WIDTH > suffix.size() ? FAMILY_MENU_ROW_WIDTH - suffix.size() : 0;
    return FamilyMenuRow{FamilyMenuTruncate(talent.name, room) + suffix, 0, 0};
}

// The Talents rows: one row per tree with its points, then the main tree,
// then the unspent points, then every learned talent by tree, row, column and
// id, so the order never depends on the order the talents were read in. A
// talent with no name or no rank held is counted in its tree but not listed.
inline std::vector<FamilyMenuRow> FamilyMenuTalentRows(int classId, std::vector<FamilyTalent> talents,
                                                       std::uint32_t unspent)
{
    FamilyTalentTotals const totals = FamilyMenuTalentTotals(talents);
    std::vector<FamilyMenuRow> rows;
    for (std::uint32_t tree = 0; tree < FAMILY_MENU_TALENT_TREES; ++tree)
    {
        rows.push_back(
            FamilyMenuRow{FamilyMenuTalentTreeWord(classId, tree) + ": " + std::to_string(totals.points[tree]), 0, 0});
    }
    std::string const main = totals.mainTree == FAMILY_MENU_NO_TREE
                                 ? std::string(FAMILY_MENU_NO_MAIN_TREE)
                                 : FamilyMenuTalentTreeWord(classId, static_cast<std::uint32_t>(totals.mainTree));
    rows.push_back(FamilyMenuRow{"Main tree: " + main, 0, 0});
    rows.push_back(FamilyMenuRow{"Unspent points: " + std::to_string(unspent), 0, 0});

    talents.erase(std::remove_if(talents.begin(), talents.end(), [](FamilyTalent const& talent)
                                 {
                                     return talent.name.empty() || talent.tree >= FAMILY_MENU_TALENT_TREES ||
                                            FamilyMenuTalentRank(talent) == 0;
                                 }),
                  talents.end());
    std::sort(talents.begin(), talents.end(), [](FamilyTalent const& a, FamilyTalent const& b)
    {
        if (a.tree != b.tree)
            return a.tree < b.tree;
        if (a.row != b.row)
            return a.row < b.row;
        if (a.column != b.column)
            return a.column < b.column;
        return a.id < b.id;
    });
    if (talents.empty())
        rows.push_back(FamilyMenuRow{FAMILY_MENU_NO_TALENTS, 0, 0});
    for (FamilyTalent const& talent : talents)
        rows.push_back(FamilyMenuTalentRow(talent));
    return rows;
}

inline std::string FamilyMenuTalentsTitle(std::string const& member, FamilyTalentTotals const& totals)
{
    return member + "'s talents: " + std::to_string(totals.spent) + " spent";
}

// THE RECIPES SECTION (#1918). First a picker of the member's professions with
// a recipe count each, then one profession's known recipes, paged, each tagged
// with its difficulty band against the member's current skill, orange first.
// The profession travels in the encoded sub-key, so the picker and its pages
// need no per-viewer state. The bands are the thresholds the bot module's
// spell listing prints: the skill line ability's trivial high and low ranks
// against the current skill value.

// The sub-key that carries the picker. A profession carries its member's own
// skill line id, which fits the 12-bit sub-key field.
constexpr std::uint32_t FAMILY_MENU_RECIPES_PICKER = 0;

// The four bands, numbered in the order a rising skill gains them: 1 orange,
// 2 yellow, 3 green, 4 grey, so a row's tag carries its band and 0 stays a
// plain row.
enum class FamilyRecipeBand : std::uint32_t
{
    Orange = 1,
    Yellow = 2,
    Green = 3,
    Grey = 4,
};

// The band a recipe reads at the member's current skill: the spell listing's
// thresholds and its integer arithmetic, unsigned division included. Grey at
// the trivial high rank, green at the midpoint of the trivial high and low
// ranks, yellow at the low rank, orange below.
inline FamilyRecipeBand FamilyMenuRecipeBand(std::uint32_t trivialHigh, std::uint32_t trivialLow,
                                             std::uint32_t skill)
{
    if (skill >= trivialHigh)
        return FamilyRecipeBand::Grey;
    if (skill >= (trivialHigh + trivialLow) / 2)
        return FamilyRecipeBand::Green;
    if (skill >= trivialLow)
        return FamilyRecipeBand::Yellow;
    return FamilyRecipeBand::Orange;
}

// One profession of the member as the adapter reads it: its skill line id,
// its name, its category in the skill line store, the member's current and
// maximum skill in it, and how many of its recipes the member knows.
struct FamilyProfession
{
    std::uint32_t skillLine{0};
    std::string name;
    int category{0};
    std::uint32_t value{0};
    std::uint32_t maxValue{0};
    std::uint32_t recipes{0};
};

// One known recipe as the adapter reads it: its spell id, its name, and the
// two ranks of its skill line ability that the bands read: the trivial high
// rank where it turns grey, and the low rank where yellow ends.
struct FamilyRecipe
{
    std::uint32_t spell{0};
    std::string name;
    std::uint32_t trivialHigh{0};
    std::uint32_t trivialLow{0};
};

// The skill line categories that carry professions, as the skill line store
// spells them, and the three secondary professions the core keeps in the
// secondary category beside Riding and the other secondaries.
constexpr int FAMILY_MENU_SKILL_CATEGORY_PROFESSION = 11;
constexpr std::uint32_t FAMILY_MENU_SKILL_FIRST_AID = 129;
constexpr std::uint32_t FAMILY_MENU_SKILL_COOKING = 185;
constexpr std::uint32_t FAMILY_MENU_SKILL_FISHING = 356;

// Whether a skill line is one of the member's professions the picker lists:
// every primary profession, and the three secondary professions. This is the
// mapping the Professions section reads too, so the two sections can never
// disagree about what a member's professions are.
inline bool FamilyMenuIsProfession(int category, std::uint32_t skillLine)
{
    if (category == FAMILY_MENU_SKILL_CATEGORY_PROFESSION)
        return true;
    if (category == FAMILY_MENU_SKILL_CATEGORY_SECONDARY)
        return skillLine == FAMILY_MENU_SKILL_FIRST_AID || skillLine == FAMILY_MENU_SKILL_COOKING ||
               skillLine == FAMILY_MENU_SKILL_FISHING;
    return false;
}

// The group a profession is listed in: 0 for the primary professions, 1 for
// the secondary ones, 2 for the rest.
inline int FamilyMenuProfessionGroup(int category)
{
    if (category == FAMILY_MENU_SKILL_CATEGORY_PROFESSION)
        return 0;
    if (category == FAMILY_MENU_SKILL_CATEGORY_SECONDARY)
        return 1;
    return 2;
}

// One picker row: the profession's name, its current over its maximum skill,
// and its recipe count. The values and the count are kept when a long name is
// cut. Choosing it opens that profession's recipes; the skill line id travels
// in the sub-key.
inline FamilyMenuRow FamilyMenuProfessionRow(FamilyProfession const& profession)
{
    std::string const suffix = " " + std::to_string(profession.value) + " / " +
                               std::to_string(profession.maxValue) + ", " +
                               std::to_string(profession.recipes) +
                               (profession.recipes == 1 ? " recipe" : " recipes");
    std::size_t const room = FAMILY_MENU_ROW_WIDTH > suffix.size() ? FAMILY_MENU_ROW_WIDTH - suffix.size() : 0;
    return FamilyMenuRow{FamilyMenuTruncate(profession.name, room) + suffix, 0, profession.skillLine};
}

// The picker's rows: primary professions first, then the secondary ones, then
// the rest, each group by name, then by skill line id, so the order never
// depends on the order the skill map hands over. A profession with no name is
// not listed.
inline std::vector<FamilyMenuRow> FamilyMenuProfessionRows(std::vector<FamilyProfession> professions)
{
    professions.erase(std::remove_if(professions.begin(), professions.end(),
                                     [](FamilyProfession const& profession) { return profession.name.empty(); }),
                      professions.end());
    std::sort(professions.begin(), professions.end(), [](FamilyProfession const& a, FamilyProfession const& b)
    {
        int const groupA = FamilyMenuProfessionGroup(a.category);
        int const groupB = FamilyMenuProfessionGroup(b.category);
        if (groupA != groupB)
            return groupA < groupB;
        if (a.name != b.name)
            return a.name < b.name;
        return a.skillLine < b.skillLine;
    });
    std::vector<FamilyMenuRow> rows;
    for (FamilyProfession const& profession : professions)
        rows.push_back(FamilyMenuProfessionRow(profession));
    return rows;
}

// THE PROFESSIONS SECTION (spec #1890). Each primary profession, then each
// secondary one, with its current and maximum skill and the recipes known in
// it. The rows are the Recipes picker's rows, read from the same professions
// and the same skill line ability walk, so the two sections can never
// disagree; here they are plain, so choosing one leaves the viewer on the
// same page.
inline std::vector<FamilyMenuRow> FamilyMenuProfessionsRows(std::vector<FamilyProfession> professions)
{
    std::vector<FamilyMenuRow> rows = FamilyMenuProfessionRows(std::move(professions));
    for (FamilyMenuRow& row : rows)
        row.key = 0;
    return rows;
}

// The Professions title: whose, and how many primary and secondary
// professions are listed. A profession with no name is not listed, so it is
// not counted either.
inline std::string FamilyMenuProfessionsTitle(std::string const& member,
                                              std::vector<FamilyProfession> const& professions)
{
    unsigned primary = 0;
    unsigned secondary = 0;
    for (FamilyProfession const& profession : professions)
    {
        if (profession.name.empty())
            continue;
        int const group = FamilyMenuProfessionGroup(profession.category);
        if (group == 0)
            ++primary;
        else if (group == 1)
            ++secondary;
    }
    return member + "'s professions: " + std::to_string(primary) + " primary, " + std::to_string(secondary) +
           " secondary";
}

// The recipes the member knows in all, as the picker's title counts them.
inline std::uint32_t FamilyMenuRecipeCount(std::vector<FamilyProfession> const& professions)
{
    std::uint32_t total = 0;
    for (FamilyProfession const& profession : professions)
        total += profession.recipes;
    return total;
}

// One recipe row: the recipe's name, with its band as the tag for the adapter
// to colour by.
inline FamilyMenuRow FamilyMenuRecipeRow(FamilyRecipe const& recipe, std::uint32_t skill)
{
    std::uint32_t const band = static_cast<std::uint32_t>(FamilyMenuRecipeBand(recipe.trivialHigh, recipe.trivialLow, skill));
    return FamilyMenuRow{FamilyMenuTruncate(recipe.name), band, 0};
}

// One profession's rows: orange first, then yellow, green and grey, each band
// by name, then by spell id, so the order never depends on the order the skill
// line ability store hands over. A recipe with no name is not listed, and two
// rows never carry one spell id.
inline std::vector<FamilyMenuRow> FamilyMenuRecipeRows(std::vector<FamilyRecipe> recipes, std::uint32_t skill)
{
    recipes.erase(std::remove_if(recipes.begin(), recipes.end(),
                                 [](FamilyRecipe const& recipe) { return recipe.name.empty(); }),
                  recipes.end());
    std::sort(recipes.begin(), recipes.end(), [](FamilyRecipe const& a, FamilyRecipe const& b)
    {
        if (a.spell != b.spell)
            return a.spell < b.spell;
        if (a.trivialHigh != b.trivialHigh)
            return a.trivialHigh < b.trivialHigh;
        return a.trivialLow < b.trivialLow;
    });
    recipes.erase(std::unique(recipes.begin(), recipes.end(),
                              [](FamilyRecipe const& a, FamilyRecipe const& b) { return a.spell == b.spell; }),
                  recipes.end());
    std::sort(recipes.begin(), recipes.end(), [skill](FamilyRecipe const& a, FamilyRecipe const& b)
    {
        std::uint32_t const bandA = static_cast<std::uint32_t>(FamilyMenuRecipeBand(a.trivialHigh, a.trivialLow, skill));
        std::uint32_t const bandB = static_cast<std::uint32_t>(FamilyMenuRecipeBand(b.trivialHigh, b.trivialLow, skill));
        if (bandA != bandB)
            return bandA < bandB;
        if (a.name != b.name)
            return a.name < b.name;
        return a.spell < b.spell;
    });
    std::vector<FamilyMenuRow> rows;
    for (FamilyRecipe const& recipe : recipes)
        rows.push_back(FamilyMenuRecipeRow(recipe, skill));
    return rows;
}

// The picker's title: whose recipes, and how many the member knows in all.
inline std::string FamilyMenuRecipesTitle(std::string const& member, std::uint32_t recipes)
{
    return member + "'s recipes: " + std::to_string(recipes) + " known";
}

// One profession's title: whose recipes of which profession, and how many.
inline std::string FamilyMenuProfessionTitle(std::string const& member, FamilyProfession const& profession)
{
    return member + "'s " + profession.name + ": " + std::to_string(profession.recipes) + " recipes";
}

// One page of the Recipes section. The picker when the sub-key carries no
// profession of the member, its own sub-key included, so a stale or forged
// choice reads as the picker rather than as some other profession; that
// profession's recipes otherwise.
inline FamilyMenuPage FamilyMenuRecipesPage(std::string const& member,
                                            std::vector<FamilyProfession> const& professions,
                                            std::vector<FamilyRecipe> const& recipes, std::uint32_t subKey,
                                            std::uint32_t page)
{
    for (FamilyProfession const& profession : professions)
        if (profession.skillLine == subKey)
            return FamilyMenuBuildPage(FamilyMenuProfessionTitle(member, profession),
                                       FamilyMenuRecipeRows(recipes, profession.value), page, true);
    return FamilyMenuBuildPage(FamilyMenuRecipesTitle(member, FamilyMenuRecipeCount(professions)),
                               FamilyMenuProfessionRows(professions), page, true);
}

// The choice Back leads to in the Recipes section: one profession's recipes
// go back to the picker, and the picker goes back to the section list.
inline FamilyMenuChoice FamilyMenuRecipesBack(std::uint32_t member, std::uint32_t subKey)
{
    if (subKey == FAMILY_MENU_RECIPES_PICKER)
        return FamilyMenuChoice{member, FamilyMenuSection::Sections, 0, 0};
    return FamilyMenuChoice{member, FamilyMenuSection::Recipes, FAMILY_MENU_RECIPES_PICKER, 0};
}

// THE BANK SECTION (#1893). Every item in the bank's main slots, then every
// item in each bank bag, paged like Bags. The live character holds its bank
// in memory from login, so a member does not need to stand at a banker. The
// header counts only the bank's own slots, never the backpack or the bags a
// member carries, which are the Bags section's.

// The bank's main slots and the bank bag slots a character can buy.
constexpr std::uint32_t FAMILY_MENU_BANK_MAIN_SLOTS = 28;
constexpr std::uint32_t FAMILY_MENU_BANK_BAG_SLOTS = 7;

// One bank slot as the adapter reads it: in the bank's main slots or in a
// bank bag, and the item in it when it holds one. A slot whose item has no
// name counts as used but is not listed, as in Bags.
struct FamilyBankSlot
{
    bool inBankBag{false};
    bool filled{false};
    FamilyBagItem item;
};

// The bank header's counts: the main slots and the bank bag slots, each used
// and in all, and the bank bag slots bought.
struct FamilyBankTally
{
    unsigned mainUsed{0};
    unsigned mainSlots{0};
    unsigned bagUsed{0};
    unsigned bagSlots{0};
    unsigned bagSlotsBought{0};
};

inline FamilyBankTally FamilyMenuBankCount(std::vector<FamilyBankSlot> const& slots, unsigned bagSlotsBought)
{
    FamilyBankTally tally;
    for (FamilyBankSlot const& slot : slots)
    {
        unsigned& used = slot.inBankBag ? tally.bagUsed : tally.mainUsed;
        unsigned& all = slot.inBankBag ? tally.bagSlots : tally.mainSlots;
        ++all;
        if (slot.filled)
            ++used;
    }
    tally.bagSlotsBought = std::min<unsigned>(bagSlotsBought, FAMILY_MENU_BANK_BAG_SLOTS);
    return tally;
}

// The Bank rows: the main slots' items first, then the bank bags' items, each
// in the order read, with the same row text as Bags.
inline std::vector<FamilyMenuRow> FamilyMenuBankRows(std::vector<FamilyBankSlot> const& slots)
{
    std::vector<FamilyMenuRow> rows;
    for (bool const inBankBag : {false, true})
        for (FamilyBankSlot const& slot : slots)
            if (slot.inBankBag == inBankBag && slot.filled && !slot.item.name.empty())
                rows.push_back(FamilyMenuBagRow(slot.item));
    return rows;
}

// The Bank title: whose bank, how many of its slots are used and free, main
// slots and bank bag slots together, and how many of the seven bank bag slots
// are bought. It is kept short so a long name still fits the header.
inline std::string FamilyMenuBankTitle(std::string const& member, FamilyBankTally const& tally)
{
    unsigned const used = tally.mainUsed + tally.bagUsed;
    unsigned const slots = tally.mainSlots + tally.bagSlots;
    unsigned const freeSlots = slots > used ? slots - used : 0;
    return member + "'s bank: " + std::to_string(used) + " used, " + std::to_string(freeSlots) + " free, " +
           std::to_string(tally.bagSlotsBought) + "/" + std::to_string(FAMILY_MENU_BANK_BAG_SLOTS) + " bags";
}

// THE GATE, checked when the menu opens and again on every choice. The viewer
// half needs no target and guards the member list; the target half adds the
// member's own checks for every page about one member.
enum class FamilyMenuRefusal : std::uint8_t
{
    None,
    Disabled,
    ViewerIsBot,
    ViewerHasNoGuild,
    NotInWorld,
    NotOnRoster,
    NotInGuild,
};

struct FamilyMenuGateReading
{
    bool enabled{false};
    bool viewerHasBotAI{true};
    std::uint32_t viewerGuild{0};
    bool targetInWorld{false};
    bool targetOnRoster{false};
    std::uint32_t targetGuild{0};
};

inline FamilyMenuRefusal FamilyMenuViewerGate(FamilyMenuGateReading const& reading)
{
    if (!reading.enabled)
        return FamilyMenuRefusal::Disabled;
    if (reading.viewerHasBotAI)
        return FamilyMenuRefusal::ViewerIsBot;
    if (reading.viewerGuild == 0)
        return FamilyMenuRefusal::ViewerHasNoGuild;
    return FamilyMenuRefusal::None;
}

inline FamilyMenuRefusal FamilyMenuTargetGate(FamilyMenuGateReading const& reading)
{
    FamilyMenuRefusal const viewer = FamilyMenuViewerGate(reading);
    if (viewer != FamilyMenuRefusal::None)
        return viewer;
    if (!reading.targetInWorld)
        return FamilyMenuRefusal::NotInWorld;
    if (!reading.targetOnRoster)
        return FamilyMenuRefusal::NotOnRoster;
    if (reading.targetGuild != reading.viewerGuild)
        return FamilyMenuRefusal::NotInGuild;
    return FamilyMenuRefusal::None;
}

inline char const* FamilyMenuRefusalLine(FamilyMenuRefusal refusal)
{
    switch (refusal)
    {
        case FamilyMenuRefusal::Disabled: return "The family menu is turned off on this realm.";
        case FamilyMenuRefusal::ViewerIsBot: return "The family menu is for seated players only.";
        case FamilyMenuRefusal::ViewerHasNoGuild: return "You are not in a guild.";
        case FamilyMenuRefusal::NotInWorld: return "That member is not in the world.";
        case FamilyMenuRefusal::NotOnRoster: return "That character is not a family member.";
        case FamilyMenuRefusal::NotInGuild: return "That member is not in your guild.";
        case FamilyMenuRefusal::None: break;
    }
    return "";
}

}  // namespace OverseerDecisions

#endif  // OVERSEER_FAMILY_MENU_H
