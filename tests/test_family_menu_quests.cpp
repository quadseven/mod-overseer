/*
 * The family menu's Quests fact producer (#1898, spec #1890).
 *
 * Checks what the viewer would see for one member's quest log: the row text
 * ("level N Title"), the ordering (complete quests first, then by level), and
 * the empty log's "nothing here" row. Compiled against
 * src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_family_menu.h"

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

}  // namespace

void Rows()
{
    FamilyMenuQuest const q{"Some Quest", 50, 1};
    FamilyMenuRow const row = FamilyMenuQuestRow(q);
    Check("a quest row shows level and title", row.text == "level 50 Some Quest");
    Check("a quest row carries its status as tag", row.tag == 1);
    Check("a quest row re-shows the page", row.key == 0);
}

void Ordering()
{
    std::vector<FamilyMenuQuest> quests{
        {"Low Incomplete", 10, 3},
        {"High Complete", 60, 1},
        {"Mid Complete", 30, 1},
        {"Low Complete", 10, 1},
        {"High Incomplete", 60, 3},
    };
    std::vector<FamilyMenuQuest> const ordered = FamilyMenuQuestOrder(quests);
    Check("complete quests come first",
          ordered[0].status == 1 && ordered[1].status == 1 && ordered[2].status == 1);
    Check("completes are level ordered",
          ordered[0].level == 10 && ordered[1].level == 30 && ordered[2].level == 60);
    Check("incompletes are level ordered", ordered[3].level == 10 && ordered[4].level == 60);
    Check("an incomplete never beats a complete", ordered[2].status == 1 && ordered[3].status == 3);
}

void Empty()
{
    std::vector<FamilyMenuRow> const facts;
    FamilyMenuPage const page = FamilyMenuBuildPage("Alpha's quests", facts, 0, true);
    Check("an empty log gives one page", page.pages == 1 && page.page == 0);
    Check("an empty log gives one row", page.rows.size() == 1);
    Check("the one row says nothing is here", page.rows.front().text == FAMILY_MENU_NOTHING_HERE);
}

int main()
{
    Rows();
    Ordering();
    Empty();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("PASS family menu quests\n");
    return 0;
}
