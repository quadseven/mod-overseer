/*
 * The family menu's page model and choice encoding (#1891, spec #1890).
 *
 * Checks what the viewer would see: which rows are on a page, whether
 * Previous and Next appear, the "page N of M" text, the cut text, the Bags
 * header and rows, and that an encoded choice decodes back to the same
 * member, section, sub-key and page. Pages count from 0 in the model, so the
 * viewer's page 1 is index 0.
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

std::vector<FamilyMenuRow> Rows(std::size_t count)
{
    std::vector<FamilyMenuRow> rows;
    for (std::size_t i = 0; i < count; ++i)
        rows.push_back(FamilyMenuRow{"row " + std::to_string(i + 1), 0, 0});
    return rows;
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

bool RoundTrips(FamilyMenuChoice const& choice)
{
    std::uint32_t sender = 0;
    std::uint32_t action = 0;
    if (!FamilyMenuPack(choice, sender, action))
        return false;
    FamilyMenuChoice back;
    if (!FamilyMenuUnpack(sender, action, back))
        return false;
    return back.member == choice.member && back.section == choice.section && back.subKey == choice.subKey &&
           back.page == choice.page;
}

bool Refused(FamilyMenuChoice const& choice)
{
    std::uint32_t sender = 7;
    std::uint32_t action = 7;
    return !FamilyMenuPack(choice, sender, action) && sender == 7 && action == 7;
}

void Paging()
{
    std::vector<FamilyMenuRow> const rows = Rows(25);

    FamilyMenuPage const first = FamilyMenuBuildPage("Alpha's bags", rows, 0, true, 10);
    Check("25 rows at page size 10 give 3 pages", first.pages == 3);
    Check("page 1 holds 10 rows", first.rows.size() == 10);
    Check("page 1 starts at the first row", !first.rows.empty() && first.rows.front().text == "row 1");
    Check("page 1 has no Previous", !first.previous);
    Check("page 1 has Next", first.next);
    Check("page 1 says page 1 of 3", first.header == "Alpha's bags, page 1 of 3");
    Check("Back appears when asked for", first.back);
    Check("Close always appears", first.close);

    FamilyMenuPage const middle = FamilyMenuBuildPage("Alpha's bags", rows, 1, true, 10);
    Check("page 2 has Previous and Next", middle.previous && middle.next);
    Check("page 2 starts at row 11", !middle.rows.empty() && middle.rows.front().text == "row 11");

    FamilyMenuPage const last = FamilyMenuBuildPage("Alpha's bags", rows, 2, true, 10);
    Check("page 3 has Previous", last.previous);
    Check("page 3 has no Next", !last.next);
    Check("page 3 holds 5 rows", last.rows.size() == 5);
    Check("page 3 ends at row 25", !last.rows.empty() && last.rows.back().text == "row 25");
    Check("page 3 says page 3 of 3", last.header == "Alpha's bags, page 3 of 3");

    FamilyMenuPage const past = FamilyMenuBuildPage("Alpha's bags", rows, 9, true, 10);
    Check("a page past the end clamps to the last page", past.page == 2);
    Check("the clamped page holds the last page's rows", past.rows.size() == 5 && !past.next && past.previous);
    Check("the clamped page says page 3 of 3", past.header == "Alpha's bags, page 3 of 3");

    FamilyMenuPage const exact = FamilyMenuBuildPage("x", Rows(20), 0, true, 10);
    Check("20 rows at page size 10 give 2 pages, not 3", exact.pages == 2);

    FamilyMenuPage const defaults = FamilyMenuBuildPage("x", rows, 0, false);
    Check("the default page size is 10", defaults.rows.size() == 10 && FAMILY_MENU_PAGE_SIZE == 10);
    Check("Back is hidden when there is nowhere to go back to", !defaults.back);

    FamilyMenuPage const empty = FamilyMenuBuildPage("Alpha's bags", {}, 0, true, 10);
    Check("an empty list gives 1 page", empty.pages == 1 && empty.page == 0);
    Check("an empty list gives one row", empty.rows.size() == 1);
    Check("the one row says nothing is here",
          !empty.rows.empty() && empty.rows.front().text == FAMILY_MENU_NOTHING_HERE);
    Check("an empty list has no Previous or Next", !empty.previous && !empty.next);
    Check("an empty list says page 1 of 1", empty.header == "Alpha's bags, page 1 of 1");

    FamilyMenuPage const emptyPast = FamilyMenuBuildPage("x", {}, 4, true, 10);
    Check("an empty list clamps a later page to page 1", emptyPast.page == 0);
}

void Truncation()
{
    std::string const shortText = "Linen Cloth";
    Check("short text is left alone", FamilyMenuTruncate(shortText) == shortText);

    std::string const exact(FAMILY_MENU_ROW_WIDTH, 'a');
    Check("text exactly the width is left alone", FamilyMenuTruncate(exact) == exact);

    std::string const longText(FAMILY_MENU_ROW_WIDTH + 20, 'b');
    std::string const cut = FamilyMenuTruncate(longText);
    Check("a long row is cut to the width", Characters(cut) == FAMILY_MENU_ROW_WIDTH);
    Check("a cut row ends with the marker", EndsWith(cut, FAMILY_MENU_TRUNCATION_MARKER));

    std::vector<FamilyMenuRow> rows{FamilyMenuRow{longText, 3, 0}};
    FamilyMenuPage const page = FamilyMenuBuildPage("x", rows, 0, true, 10);
    Check("the page model cuts a long row", !page.rows.empty() && page.rows.front().text == cut);
    Check("cutting keeps the row's tag", !page.rows.empty() && page.rows.front().tag == 3);

    // Each e-acute is two bytes and one character: a cut never splits one.
    std::string accents;
    for (std::size_t i = 0; i < FAMILY_MENU_ROW_WIDTH + 5; ++i)
        accents += "\xC3\xA9";
    std::string const cutAccents = FamilyMenuTruncate(accents);
    Check("a multi-byte row is cut by characters", Characters(cutAccents) == FAMILY_MENU_ROW_WIDTH);
    Check("a multi-byte cut ends with the marker", EndsWith(cutAccents, FAMILY_MENU_TRUNCATION_MARKER));
    std::string const body = cutAccents.substr(0, cutAccents.size() - 3);
    Check("a multi-byte cut never splits a character", body.size() % 2 == 0);

    std::string const longTitle(FAMILY_MENU_ROW_WIDTH + 10, 'c');
    FamilyMenuPage const titled = FamilyMenuBuildPage(longTitle, {}, 0, true, 10);
    Check("a long title is cut before the page count",
          EndsWith(titled.header, std::string(FAMILY_MENU_TRUNCATION_MARKER) + ", page 1 of 1"));
}

void Encoding()
{
    Check("the member list round-trips", RoundTrips({0, FamilyMenuSection::Members, 0, 0}));
    Check("the member list's last page round-trips",
          RoundTrips({0, FamilyMenuSection::Members, 0, FAMILY_MENU_MAX_PAGE}));
    Check("a section list round-trips", RoundTrips({42, FamilyMenuSection::Sections, 0, 0}));
    Check("the lowest member round-trips", RoundTrips({1, FamilyMenuSection::Bags, 0, 0}));
    Check("the highest member round-trips", RoundTrips({0xFFFFFFFFu, FamilyMenuSection::Bags, 0, 0}));
    Check("the highest sub-key round-trips", RoundTrips({42, FamilyMenuSection::Bags, FAMILY_MENU_MAX_SUB_KEY, 0}));
    Check("the highest page round-trips", RoundTrips({42, FamilyMenuSection::Bags, 0, FAMILY_MENU_MAX_PAGE}));
    Check("every field at its top round-trips",
          RoundTrips({0xFFFFFFFFu, FamilyMenuSection::Bags, FAMILY_MENU_MAX_SUB_KEY, FAMILY_MENU_MAX_PAGE}));
    Check("Close round-trips", RoundTrips({0, FamilyMenuSection::Close, 0, 0}));

    std::uint32_t sender = 0;
    std::uint32_t action = 0;
    Check("a choice packs", FamilyMenuPack({42, FamilyMenuSection::Bags, 5, 2}, sender, action));
    Check("the member travels in the sender", sender == 42);
    Check("the section, sub-key and page travel in the action", action == ((3u << 24) | (5u << 12) | 2u));

    Check("a sub-key past its field is rejected, not wrapped",
          Refused({42, FamilyMenuSection::Bags, FAMILY_MENU_MAX_SUB_KEY + 1, 0}));
    Check("a page past its field is rejected, not wrapped",
          Refused({42, FamilyMenuSection::Bags, 0, FAMILY_MENU_MAX_PAGE + 1}));
    // 200 is far past the last section and short of Close (255), so adding a
    // section does not turn this example into a known one.
    Check("an unknown section is rejected", Refused({42, static_cast<FamilyMenuSection>(200), 0, 0}));
    Check("a member's page with no member is rejected", Refused({0, FamilyMenuSection::Bags, 0, 0}));
    Check("the member list carrying a member is rejected", Refused({42, FamilyMenuSection::Members, 0, 0}));
    Check("Close carrying a page is rejected", Refused({0, FamilyMenuSection::Close, 0, 1}));

    FamilyMenuChoice untouched{9, FamilyMenuSection::Sections, 0, 0};
    Check("an action with section 0 is rejected", !FamilyMenuUnpack(42, 0, untouched));
    Check("an action with an unknown section is rejected", !FamilyMenuUnpack(42, 200u << 24, untouched));
    Check("a Bags action with sender 0 is rejected", !FamilyMenuUnpack(0, 3u << 24, untouched));
    Check("a member-list action with a sender is rejected", !FamilyMenuUnpack(42, 1u << 24, untouched));
    Check("a Close action with a page is rejected", !FamilyMenuUnpack(0, (255u << 24) | 1u, untouched));
    Check("a refused unpack leaves the choice untouched",
          untouched.member == 9 && untouched.section == FamilyMenuSection::Sections);
}

void Bags()
{
    Check("the Bags title carries used and free slots",
          FamilyMenuBagsTitle("Alpha", 23, 64) == "Alpha's bags: 23 used, 41 free");
    Check("full bags show 0 free", FamilyMenuBagsTitle("Alpha", 16, 16) == "Alpha's bags: 16 used, 0 free");

    FamilyMenuRow const single = FamilyMenuBagRow(FamilyBagItem{"Hearthstone", 1, 1});
    Check("a single item shows no stack count", single.text == "Hearthstone");
    Check("a row's quality is its tag", single.tag == 1);
    Check("a bag row is a plain row", single.key == 0);

    FamilyMenuRow const stack = FamilyMenuBagRow(FamilyBagItem{"Linen Cloth", 12, 1});
    Check("a stack above 1 shows its count", stack.text == "Linen Cloth x12");

    FamilyMenuRow const epic = FamilyMenuBagRow(FamilyBagItem{"Band of Accuria", 1, 4});
    Check("an epic item carries quality 4", epic.tag == 4);

    std::string const longName(FAMILY_MENU_ROW_WIDTH + 10, 'd');
    FamilyMenuRow const longStack = FamilyMenuBagRow(FamilyBagItem{longName, 20, 2});
    Check("a long stacked name keeps its count", EndsWith(longStack.text, "... x20"));
    Check("a long stacked name fits the width", Characters(longStack.text) == FAMILY_MENU_ROW_WIDTH);

    std::vector<FamilyMenuRow> rows;
    for (int i = 0; i < 12; ++i)
        rows.push_back(FamilyMenuBagRow(FamilyBagItem{"Item " + std::to_string(i), 1, 0}));
    FamilyMenuPage const page = FamilyMenuBuildPage(FamilyMenuBagsTitle("Alpha", 12, 20), rows, 1, true);
    Check("the Bags header carries slots and the page count",
          page.header == "Alpha's bags: 12 used, 8 free, page 2 of 2");
    Check("the Bags second page holds the last 2 rows", page.rows.size() == 2);
}

void Members()
{
    FamilyMenuRow const row = FamilyMenuMemberRow(FamilyMenuMember{77, "Alpha", 60, 1});
    Check("a member row shows name, level and class", row.text == "Alpha, level 60 Warrior");
    Check("choosing a member row opens that member", row.key == 77);

    std::vector<FamilyMenuRow> const sections = FamilyMenuSectionRows();
    bool bags = false;
    bool quests = false;
    for (FamilyMenuRow const& section : sections)
    {
        if (section.text == "Bags" && section.key == static_cast<std::uint32_t>(FamilyMenuSection::Bags))
            bags = true;
        if (section.text == "Quests" && section.key == static_cast<std::uint32_t>(FamilyMenuSection::Quests))
            quests = true;
    }
    Check("the section list has Bags and Quests, and choosing them opens their sections", bags && quests);
}

void Gate()
{
    FamilyMenuGateReading open;
    open.enabled = true;
    open.viewerHasBotAI = false;
    open.viewerGuild = 5;
    open.targetInWorld = true;
    open.targetOnRoster = true;
    open.targetGuild = 5;
    Check("a seated guildmate opens a roster member", FamilyMenuTargetGate(open) == FamilyMenuRefusal::None);
    Check("the viewer half opens too", FamilyMenuViewerGate(open) == FamilyMenuRefusal::None);

    FamilyMenuGateReading r = open;
    r.enabled = false;
    Check("the switch off refuses first", FamilyMenuTargetGate(r) == FamilyMenuRefusal::Disabled);
    r = open;
    r.viewerHasBotAI = true;
    Check("a bot viewer is refused", FamilyMenuViewerGate(r) == FamilyMenuRefusal::ViewerIsBot);
    Check("a bot viewer is refused for a member too", FamilyMenuTargetGate(r) == FamilyMenuRefusal::ViewerIsBot);
    r = open;
    r.viewerGuild = 0;
    r.targetGuild = 0;
    Check("a viewer with no guild is refused, even beside a guildless member",
          FamilyMenuTargetGate(r) == FamilyMenuRefusal::ViewerHasNoGuild);
    r = open;
    r.targetInWorld = false;
    Check("a member out of the world is refused", FamilyMenuTargetGate(r) == FamilyMenuRefusal::NotInWorld);
    r = open;
    r.targetOnRoster = false;
    Check("a character off the roster is refused", FamilyMenuTargetGate(r) == FamilyMenuRefusal::NotOnRoster);
    r = open;
    r.targetGuild = 6;
    Check("a member of another guild is refused", FamilyMenuTargetGate(r) == FamilyMenuRefusal::NotInGuild);

    FamilyMenuGateReading const unread;
    Check("an unread reading refuses", FamilyMenuTargetGate(unread) != FamilyMenuRefusal::None);

    Check("every refusal has a line",
          std::string(FamilyMenuRefusalLine(FamilyMenuRefusal::Disabled)).size() > 0 &&
              std::string(FamilyMenuRefusalLine(FamilyMenuRefusal::ViewerIsBot)).size() > 0 &&
              std::string(FamilyMenuRefusalLine(FamilyMenuRefusal::ViewerHasNoGuild)).size() > 0 &&
              std::string(FamilyMenuRefusalLine(FamilyMenuRefusal::NotInWorld)).size() > 0 &&
              std::string(FamilyMenuRefusalLine(FamilyMenuRefusal::NotOnRoster)).size() > 0 &&
              std::string(FamilyMenuRefusalLine(FamilyMenuRefusal::NotInGuild)).size() > 0);
}

}  // namespace

int main()
{
    Paging();
    Truncation();
    Encoding();
    Bags();
    Members();
    Gate();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("PASS family menu page model\n");
    return 0;
}
