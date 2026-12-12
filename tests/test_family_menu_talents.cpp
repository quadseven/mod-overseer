/*
 * The family menu's Talents section (#1899, spec #1890).
 *
 * Checks what the viewer would see: the points in each of the member's three
 * trees by tree name, the main tree and the unspent points, then every talent
 * learned with its rank, by tree, row and column; points counted the way the
 * talent probe counts them and the main tree picked the way the probe picks
 * it, ties included; a long name cut with its ranks kept; paging like the
 * other sections; a member with no talent learned; and the section's place in
 * each member's section list.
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

constexpr int WARRIOR = 1;

FamilyTalent Talent(std::uint32_t id, std::uint32_t tree, std::uint32_t row, std::uint32_t column,
                    std::string const& name, std::uint32_t rank, std::uint32_t maxRank)
{
    FamilyTalent talent;
    talent.id = id;
    talent.tree = tree;
    talent.row = row;
    talent.column = column;
    talent.name = name;
    talent.heldRanks = rank ? 1u << (rank - 1) : 0;
    talent.maxRank = maxRank;
    return talent;
}

// A fixed reading, in the scrambled order the talent store hands it over:
// 9 points in the first tree, 5 in the second, 1 in the third.
std::vector<FamilyTalent> Reading()
{
    return {
        Talent(130, 1, 0, 1, "Cruelty", 5, 5),
        Talent(121, 0, 1, 0, "Tactical Mastery", 3, 3),
        Talent(1601, 2, 0, 1, "Improved Bloodrage", 1, 2),
        Talent(124, 0, 0, 0, "Improved Heroic Strike", 3, 3),
        Talent(126, 0, 0, 1, "Deflection", 3, 5),
    };
}

std::vector<std::string> Texts(std::vector<FamilyMenuRow> const& rows)
{
    std::vector<std::string> out;
    for (FamilyMenuRow const& row : rows)
        out.push_back(row.text);
    return out;
}

void Totals()
{
    FamilyTalentTotals const totals = FamilyMenuTalentTotals(Reading());
    Check("the first tree holds 9 points", totals.points[0] == 9);
    Check("the second tree holds 5 points", totals.points[1] == 5);
    Check("the third tree holds 1 point", totals.points[2] == 1);
    Check("15 points are spent", totals.spent == 15);
    Check("the tree with the most points is the main tree", totals.mainTree == 0);

    // The probe adds the rank number of every rank held, so a talent holding
    // ranks 1 and 3 adds 4 and reads rank 3.
    FamilyTalent both = Talent(1, 2, 0, 0, "Both", 3, 3);
    both.heldRanks |= 1u;
    Check("a talent's points are the rank numbers of every rank held", FamilyMenuTalentPoints(both) == 4);
    Check("a talent's rank is the highest rank held", FamilyMenuTalentRank(both) == 3);
    Check("a talent held at no rank adds nothing", FamilyMenuTalentPoints(Talent(2, 0, 0, 0, "None", 0, 5)) == 0);

    // A talent outside the three trees is not counted, as the probe skips it.
    std::vector<FamilyTalent> outside = Reading();
    outside.push_back(Talent(3, 3, 0, 0, "Elsewhere", 5, 5));
    Check("a talent outside the three trees is not counted", FamilyMenuTalentTotals(outside).spent == 15);
}

void Ties()
{
    // The probe starts from the first tree and moves only to a tree with
    // strictly more points, so a tie goes to the lowest tree.
    std::vector<FamilyTalent> firstTwo = {Talent(1, 0, 0, 0, "A", 5, 5), Talent(2, 1, 0, 0, "B", 5, 5)};
    Check("a tie between the first two trees goes to the first", FamilyMenuTalentTotals(firstTwo).mainTree == 0);
    std::vector<FamilyTalent> lastTwo = {Talent(1, 2, 0, 0, "A", 5, 5), Talent(2, 1, 0, 0, "B", 5, 5),
                                         Talent(3, 0, 0, 0, "C", 1, 5)};
    Check("a tie between the last two trees goes to the second", FamilyMenuTalentTotals(lastTwo).mainTree == 1);
    std::vector<FamilyTalent> all = {Talent(1, 2, 0, 0, "A", 2, 5), Talent(2, 1, 0, 0, "B", 2, 5),
                                     Talent(3, 0, 0, 0, "C", 2, 5)};
    Check("a three-way tie goes to the first tree", FamilyMenuTalentTotals(all).mainTree == 0);
    std::vector<FamilyTalent> third = {Talent(1, 2, 0, 0, "A", 3, 5), Talent(2, 0, 0, 0, "B", 2, 5)};
    Check("the third tree is main when it holds the most", FamilyMenuTalentTotals(third).mainTree == 2);
}

void Order()
{
    std::vector<std::string> const want = {
        "Arms: 9",
        "Fury: 5",
        "Protection: 1",
        "Main tree: Arms",
        "Unspent points: 2",
        "Improved Heroic Strike 3 / 3",
        "Deflection 3 / 5",
        "Tactical Mastery 3 / 3",
        "Cruelty 5 / 5",
        "Improved Bloodrage 1 / 2",
    };
    Check("the rows read trees, main tree, unspent, then talents by tree, row and column",
          Texts(FamilyMenuTalentRows(WARRIOR, Reading(), 2)) == want);

    std::vector<FamilyTalent> reversed = Reading();
    std::vector<FamilyTalent> backwards(reversed.rbegin(), reversed.rend());
    Check("the order does not depend on the reading's order", Texts(FamilyMenuTalentRows(WARRIOR, backwards, 2)) == want);

    // Two talents in one place are listed by id.
    std::vector<FamilyTalent> same = {Talent(9, 0, 0, 0, "Nine", 1, 1), Talent(8, 0, 0, 0, "Eight", 1, 1)};
    std::vector<FamilyMenuRow> const rows = FamilyMenuTalentRows(WARRIOR, same, 0);
    Check("two talents in one place are listed by id", rows.size() == 7 && rows[5].text == "Eight 1 / 1");
}

void RowText()
{
    Check("a talent row reads name, rank and ranks",
          FamilyMenuTalentRow(Talent(1, 0, 0, 0, "Deflection", 3, 5)).text == "Deflection 3 / 5");
    std::string const name(60, 'n');
    std::string const cut = FamilyMenuTalentRow(Talent(1, 0, 0, 0, name, 2, 5)).text;
    Check("a long name is cut to the row width", cut.size() == FAMILY_MENU_ROW_WIDTH);
    Check("a long name keeps its ranks", cut.size() > 9 && cut.substr(cut.size() - 9) == "... 2 / 5");

    std::vector<FamilyTalent> nameless = Reading();
    nameless.push_back(Talent(5, 1, 3, 0, "", 2, 2));
    std::vector<FamilyMenuRow> const rows = FamilyMenuTalentRows(WARRIOR, nameless, 0);
    Check("a talent with no name is counted in its tree", rows[1].text == "Fury: 7");
    Check("a talent with no name is not listed", rows.size() == 10);

    Check("a class this does not know reads its trees by number",
          Texts(FamilyMenuTalentRows(0, Reading(), 0))[0] == "Tree 1: 9");
    Check("a known class reads its own tree names", FamilyMenuTalentTreeWord(WARRIOR, 2) == "Protection");
}

void Paging()
{
    std::vector<FamilyTalent> many = Reading();
    for (std::uint32_t i = 0; i < 6; ++i)
        many.push_back(Talent(200 + i, 2, 1 + i, 0, "Extra " + std::to_string(i), 1, 1));
    std::vector<FamilyMenuRow> const rows = FamilyMenuTalentRows(WARRIOR, many, 0);
    Check("five header rows and eleven talents", rows.size() == 16);
    FamilyTalentTotals const totals = FamilyMenuTalentTotals(many);
    FamilyMenuPage const first = FamilyMenuBuildPage(FamilyMenuTalentsTitle("Alpha", totals), rows, 0, true);
    Check("the header reads the points spent and the page",
          first.header == "Alpha's talents: 21 spent, page 1 of 2");
    Check("page 1 holds ten rows and offers Next", first.rows.size() == 10 && first.next && !first.previous);
    FamilyMenuPage const second = FamilyMenuBuildPage(FamilyMenuTalentsTitle("Alpha", totals), rows, 1, true);
    Check("page 2 holds the last six talents and offers Previous",
          second.rows.size() == 6 && second.previous && !second.next && second.rows[5].text == "Extra 5 1 / 1");
}

void Empty()
{
    std::vector<FamilyMenuRow> const rows = FamilyMenuTalentRows(WARRIOR, {}, 0);
    std::vector<std::string> const want = {"Arms: 0", "Fury: 0", "Protection: 0", "Main tree: none",
                                           "Unspent points: 0", "No talents learned."};
    Check("a member with no talent learned reads zero points, no main tree and no talents", Texts(rows) == want);
    Check("a member with no talent learned has no main tree", FamilyMenuTalentTotals({}).mainTree == FAMILY_MENU_NO_TREE);
    std::vector<FamilyMenuRow> const unspent = FamilyMenuTalentRows(WARRIOR, {}, 71);
    Check("a member with every point unspent shows them", unspent[4].text == "Unspent points: 71");
    FamilyMenuPage const page = FamilyMenuBuildPage(FamilyMenuTalentsTitle("Alpha", FamilyMenuTalentTotals({})), rows,
                                                    0, true);
    Check("no talents read 0 spent", page.header == "Alpha's talents: 0 spent, page 1 of 1");
}

void SectionList()
{
    std::vector<FamilyMenuRow> const sections = FamilyMenuSectionRows();
    std::size_t gear = sections.size();
    std::size_t talents = sections.size();
    unsigned listed = 0;
    for (std::size_t i = 0; i < sections.size(); ++i)
    {
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Gear))
            gear = i;
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Talents))
        {
            talents = i;
            ++listed;
            Check("the Talents entry reads Talents", sections[i].text == "Talents");
        }
    }
    Check("Talents is listed once", listed == 1);
    std::size_t quests = sections.size();
    for (std::size_t i = 0; i < sections.size(); ++i)
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Quests))
            quests = i;
    Check("Talents comes after Gear, before Quests", gear < talents && talents < quests);
    std::size_t recipes = sections.size();
    for (std::size_t i = 0; i < sections.size(); ++i)
        if (sections[i].key == static_cast<std::uint32_t>(FamilyMenuSection::Recipes))
            recipes = i;
    Check("Quests comes after Talents, before Recipes", quests + 1 < sections.size() && quests < recipes);
    Check("Recipes comes last, after Quests", recipes + 1 == sections.size());

    std::uint32_t sender = 0;
    std::uint32_t action = 0;
    FamilyMenuChoice back;
    Check("a Talents page packs", FamilyMenuPack({42, FamilyMenuSection::Talents, 0, 1}, sender, action));
    Check("a Talents page unpacks to the same page", FamilyMenuUnpack(sender, action, back) && back.member == 42 &&
                                                         back.section == FamilyMenuSection::Talents && back.page == 1);
    Check("a Talents page with no member is rejected",
          !FamilyMenuPack({0, FamilyMenuSection::Talents, 0, 0}, sender, action));
}

}  // namespace

int main()
{
    Totals();
    Ties();
    Order();
    RowText();
    Paging();
    Empty();
    SectionList();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("PASS family menu talents section\n");
    return 0;
}
