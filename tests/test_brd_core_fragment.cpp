/*
 * Each attunement holder loots the Core Fragment chest (mod-overseer#1456).
 *
 * Attunement to the Core (7848 Alliance, 7487 Horde) ends in one Core Fragment
 * (18412) from the chest (gameobject 179553) beside the Molten Bridge. The
 * rules in src/overseer_brd_core_fragment.h pick the members, judge each walk
 * and end it, send a guild finder run on to the chest, and name why a holder got
 * no fragment; the adapter's wiring is pinned in the source because it needs a
 * worldserver.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_brd_core_fragment.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

using namespace OverseerDecisions;

namespace
{

int failures = 0;

void Expect(bool condition, char const* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

std::string Read(char const* path)
{
    std::ifstream source(path);
    std::ostringstream contents;
    contents << source.rdbuf();
    return contents.str();
}

BrdCoreFragmentMember Member(char const* name, bool quest, unsigned fragments, bool alive = true)
{
    BrdCoreFragmentMember m;
    m.name = name;
    m.aliveInside = alive;
    m.holdsQuest = quest;
    m.fragments = fragments;
    return m;
}

void TheWanters()
{
    Expect(BRD_CORE_FRAGMENT_CHEST == 179553 && BRD_CORE_FRAGMENT == 18412 &&
               BRD_ATTUNE_CORE_ALLIANCE == 7848 && BRD_ATTUNE_CORE_HORDE == 7487,
           "the chest, the item and both quests are the ones the ticket names");

    std::vector<BrdCoreFragmentMember> party = {Member("Zug", false, 0), Member("Oz", true, 0),
                                                Member("Uzza", true, 0)};
    std::vector<std::string> const wanters = BrdCoreFragmentWanters(BRD_MAP_ID, party);
    Expect(wanters.size() == 2 && wanters[0] == "Oz" && wanters[1] == "Uzza",
           "every member with the quest and no fragment wants it, in the party's order");
    Expect(BrdCoreFragmentWanters(36, party).empty(), "no other dungeon gets a detour");

    std::vector<BrdCoreFragmentMember> none = {Member("Zug", false, 0), Member("Oz", false, 0)};
    Expect(BrdCoreFragmentWanters(BRD_MAP_ID, none).empty(),
           "a run with no quest holder adds no detour");
    std::vector<BrdCoreFragmentMember> has = {Member("Oz", true, 1)};
    Expect(BrdCoreFragmentWanters(BRD_MAP_ID, has).empty(),
           "a member already holding the fragment is skipped");
    std::vector<BrdCoreFragmentMember> dead = {Member("Oz", true, 0, false)};
    Expect(BrdCoreFragmentWanters(BRD_MAP_ID, dead).empty(), "a dead member is walked nowhere");
}

void TheSkipReasonsAndLines()
{
    Expect(BrdCoreFragmentSkipFor(Member("A", false, 0)) == BrdCoreFragmentSkip::NoQuest,
           "no quest is skipped for the quest");
    Expect(BrdCoreFragmentSkipFor(Member("A", true, 2)) == BrdCoreFragmentSkip::HoldsFragment,
           "a holder of the fragment is skipped for it");
    Expect(BrdCoreFragmentSkipFor(Member("A", true, 0, false)) == BrdCoreFragmentSkip::NotInside,
           "a member not alive inside is skipped for that");
    Expect(BrdCoreFragmentSkipFor(Member("A", true, 0)) == BrdCoreFragmentSkip::None,
           "a quest holder with none wants it");

    Expect(BrdCoreFragmentLine("Oz", "") == "core fragment: Oz looted", "the looted line");
    Expect(BrdCoreFragmentLine("Zug", BrdCoreFragmentSkipWord(BrdCoreFragmentSkip::NoQuest)) ==
               "core fragment: Zug skipped (no attunement quest)",
           "the skipped line names the reason");
}

void TheReach()
{
    Expect(BrdCoreFragmentAtChest(0.f) && BrdCoreFragmentAtChest(BRD_CORE_FRAGMENT_LOOT_YARDS),
           "within the loot reach is at the chest");
    Expect(!BrdCoreFragmentAtChest(BRD_CORE_FRAGMENT_LOOT_YARDS + 0.1f), "beyond it is not");
    Expect(!BrdCoreFragmentAtChest(-1.f) && !BrdCoreFragmentClose(-1.f),
           "an unread distance never counts");
    Expect(BRD_CORE_FRAGMENT_LOOT_YARDS < 5.0f,
           "the reach is inside a chest's usual interaction distance");
    Expect(BrdCoreFragmentClose(BRD_CORE_FRAGMENT_CLOSE_YARDS) &&
               !BrdCoreFragmentClose(BRD_CORE_FRAGMENT_CLOSE_YARDS + 1.f),
           "the last stretch is the member's own inside 25 yards");
}

BrdCoreFragmentFacts Facts(std::vector<std::string> wanters, float yards, std::time_t now,
                           bool chest = true, bool fighting = false)
{
    BrdCoreFragmentFacts f;
    f.wanters = std::move(wanters);
    f.chestFound = chest;
    f.tombDone = true;
    f.yards = yards;
    f.now = now;
    f.inCombat = fighting;
    return f;
}

void TheVisit()
{
    BrdCoreFragmentClock clock;
    BrdCoreFragmentVerdict v = BrdCoreFragmentNext(Facts({}, 40.f, 1000), clock);
    Expect(v.step == BrdCoreFragmentStep::Nothing && !v.clock.started,
           "nobody wants it: no detour");

    v = BrdCoreFragmentNext(Facts({"Oz"}, 40.f, 1000, false), clock);
    Expect(v.step == BrdCoreFragmentStep::Nothing && !v.clock.started,
           "the world holds no chest: the run never walks");

    v = BrdCoreFragmentNext(Facts({"Oz"}, 40.f, 1000, true, true), clock);
    Expect(v.step == BrdCoreFragmentStep::Nothing && !v.clock.started,
           "the member is fighting: the visit is not begun mid-fight");

    v = BrdCoreFragmentNext(Facts({"Oz", "Uzza"}, 300.f, 1000), clock);
    Expect(v.step == BrdCoreFragmentStep::Walk && v.clock.started && v.clock.current == "Oz",
           "a wanter: the party walks to the chest, the first member's turn");
    clock = v.clock;

    v = BrdCoreFragmentNext(Facts({"Oz", "Uzza"}, 200.f, 1100, true, true), clock);
    Expect(v.step == BrdCoreFragmentStep::Walk && v.clock.best == 200.f,
           "a walk under way is carried on through a fight, and nearer is progress");
    clock = v.clock;
    v = BrdCoreFragmentNext(Facts({"Oz", "Uzza"}, -1.f, 1200), clock);
    Expect(v.step == BrdCoreFragmentStep::Walk && v.clock.best == 200.f,
           "an unread poll carries the walk as it is");

    v = BrdCoreFragmentNext(Facts({"Oz", "Uzza"}, 6.f, 1300), clock);
    Expect(v.step == BrdCoreFragmentStep::Walk, "6 yards is the last stretch, not yet a loot");
    clock = v.clock;
    v = BrdCoreFragmentNext(Facts({"Oz", "Uzza"}, 3.f, 1310), clock);
    Expect(v.step == BrdCoreFragmentStep::Loot && v.clock.lootTries == 1,
           "at the chest the member opens it");
    clock = v.clock;

    // Oz now holds the fragment: his turn ends, Uzza's begins at the chest.
    v = BrdCoreFragmentNext(Facts({"Uzza"}, 3.f, 1320), clock);
    Expect(v.ended == "Oz" && v.step == BrdCoreFragmentStep::Loot && v.clock.current == "Uzza" &&
               v.clock.lootTries == 1,
           "the first member's turn ends and the next member opens the chest");
    clock = v.clock;

    v = BrdCoreFragmentNext(Facts({}, 3.f, 1330), clock);
    Expect(v.ended == "Uzza" && v.step == BrdCoreFragmentStep::Done && v.clock.over,
           "nobody is left: done, and the clear goes on");
    v = BrdCoreFragmentNext(Facts({"Zug"}, 40.f, 1400), v.clock);
    Expect(v.step == BrdCoreFragmentStep::Nothing, "the chest is visited once per run");
}

void TheBounds()
{
    BrdCoreFragmentClock clock;
    BrdCoreFragmentVerdict v = BrdCoreFragmentNext(Facts({"Oz", "Uzza"}, 450.f, 0), clock);
    clock = v.clock;
    v = BrdCoreFragmentNext(Facts({"Oz", "Uzza"}, 445.f, BRD_CORE_FRAGMENT_WALK_SECONDS - 1), clock);
    Expect(v.step == BrdCoreFragmentStep::Walk,
           "five yards nearer is not progress, but inside the bound");
    clock = v.clock;
    v = BrdCoreFragmentNext(Facts({"Oz", "Uzza"}, 445.f, BRD_CORE_FRAGMENT_WALK_SECONDS), clock);
    Expect(v.step == BrdCoreFragmentStep::Skip && v.gaveUp == "Oz" && !v.reason.empty() &&
               !v.clock.over,
           "a walk no 10 yards nearer for the bound gives that member up, not the run");
    clock = v.clock;
    v = BrdCoreFragmentNext(Facts({"Oz", "Uzza"}, 445.f, BRD_CORE_FRAGMENT_WALK_SECONDS + 5), clock);
    Expect(v.clock.current == "Uzza" && v.step == BrdCoreFragmentStep::Walk,
           "the given-up member is not asked again; the next member's turn begins");

    clock = BrdCoreFragmentClock{};
    for (unsigned attempt = 1; attempt <= BRD_CORE_FRAGMENT_LOOT_TRIES; ++attempt)
    {
        v = BrdCoreFragmentNext(Facts({"Oz"}, 2.f, 100 + attempt), clock);
        Expect(v.step == BrdCoreFragmentStep::Loot && v.clock.lootTries == attempt,
               "each opening of the chest is a loot step");
        clock = v.clock;
    }
    v = BrdCoreFragmentNext(Facts({"Oz"}, 2.f, 200), clock);
    Expect(v.step == BrdCoreFragmentStep::Skip && v.gaveUp == "Oz",
           "three openings with the fragment still missing give the member up");
    v = BrdCoreFragmentNext(Facts({"Oz"}, 2.f, 210), v.clock);
    Expect(v.step == BrdCoreFragmentStep::Done && v.clock.over,
           "with every member settled the visit is done");

    clock = BrdCoreFragmentClock{};
    v = BrdCoreFragmentNext(Facts({"Oz"}, 40.f, 0), clock);
    v = BrdCoreFragmentNext(Facts({"Oz"}, 40.f, 30, false), v.clock);
    Expect(v.step == BrdCoreFragmentStep::GiveUp && v.clock.over,
           "a chest that leaves the world mid-visit gives the visit up");
}

// A fight inside: nobody opens the chest or takes the last step to it until it is
// over, no opening is spent, and the walk's own bound ends the wait.
void AFightAtTheChestIsWaitedOut()
{
    BrdCoreFragmentClock const begun =
        BrdCoreFragmentNext(Facts({"Oz"}, 40.f, 0), BrdCoreFragmentClock{}).clock;
    BrdCoreFragmentFacts f = Facts({"Oz"}, 2.f, 100);
    f.partyFights = true;
    BrdCoreFragmentVerdict v = BrdCoreFragmentNext(f, begun);
    Expect(v.step == BrdCoreFragmentStep::Walk && v.clock.lootTries == 0,
           "a member at the chest does not open it while the party fights");
    f.now = 100 + BRD_CORE_FRAGMENT_WALK_SECONDS;
    Expect(BrdCoreFragmentNext(f, v.clock).step == BrdCoreFragmentStep::Skip,
           "a fight that does not end gives the member up at the walk's bound");
    f.now = 130;
    f.partyFights = false;
    v = BrdCoreFragmentNext(f, v.clock);
    Expect(v.step == BrdCoreFragmentStep::Loot && v.clock.lootTries == 1,
           "after the fight it opens the chest");

    std::ifstream in("src/mod_overseer.cpp");
    std::string const src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::size_t const visit = src.find("    bool StepBrdCoreFragmentVisit(");
    std::size_t const reads = src.find("facts.partyFights = facts.partyFights || p->IsInCombat();",
                                       visit);
    std::size_t const asks = src.find("D::BrdCoreFragmentNext(facts, before)", visit);
    std::size_t const last = src.find("if (!facts.partyFights && !member->isMoving())", asks);
    Expect(visit != std::string::npos && reads < asks && last != std::string::npos,
           "the visit reads every member's fight, and the last step asks it too");
}

// The chest stands past the Tomb of the Seven, whose exit the core opens only at
// DONE, so a party at the entrance is not walked at it.
void TheTombComesFirst()
{
    Expect(BRD_DATA_TOMB_OF_SEVEN == 4 && BRD_DATA_DONE == 3,
           "the tomb's instance data and DONE are the core's own values");
    BrdCoreFragmentFacts f = Facts({"Oz"}, 900.f, 1000);
    f.tombDone = false;
    BrdCoreFragmentVerdict v = BrdCoreFragmentNext(f, BrdCoreFragmentClock{});
    Expect(v.step == BrdCoreFragmentStep::Nothing && !v.clock.started,
           "the Tomb of the Seven is not done: the visit is not begun");
    f.tombDone = true;
    v = BrdCoreFragmentNext(f, BrdCoreFragmentClock{});
    Expect(v.step == BrdCoreFragmentStep::Walk && v.clock.started, "done: the party walks");
    f.tombDone = false;
    f.now = 1010;
    v = BrdCoreFragmentNext(f, v.clock);
    Expect(v.step == BrdCoreFragmentStep::Walk, "a visit under way is not taken back");
}

// Guild finder run 9230, 2026-12-20, "cleared, every boss is down, 8 of 8": its
// members in seat order, one of them holding 7487 and no fragment.
std::vector<BrdCoreFragmentMember> Run9230()
{
    return {Member("Dreadlox", false, 0), Member("Blingz", true, 0), Member("Grumbles", false, 0),
            Member("Bongo", false, 0), Member("Everymon", false, 0)};
}

BrdCoreFragmentGuildFacts Cleared(std::vector<BrdCoreFragmentMember> const& party, bool opener)
{
    BrdCoreFragmentGuildFacts f;
    f.wanters = BrdCoreFragmentWanters(BRD_MAP_ID, party);
    f.wing.mapId = 230;
    // brd-db is bits 0 to 8, and the brain's roster leaves out bit 3, the Ring of
    // Law: 8 bosses, all credited.
    f.wing.brainMask = 0x1F7u;
    f.wing.credited = 0x1F7u;
    f.wing.doorsOpen = opener;
    f.wing.now = 1000;
    return f;
}

void TheGuildRunAsksToo()
{
    // The party the finder refused on 2026-12-20 (row 9200) had a rogue who
    // picks locks at 250, which opens lock 680.
    std::vector<BrdCoreFragmentMember> const rogue = {
        Member("Bigzug", false, 0), Member("Blingz", true, 0), Member("Cooltusk", false, 0),
        Member("Grumbles", false, 0), Member("Workwork", false, 0)};
    BrdCoreFragmentGuildFacts f = Cleared(rogue, true);
    Expect(BrdCoreFragmentGuildNext(f) == BrdCoreFragmentGuildStep::ChainUpperCity,
           "a cleared guild run with a holder and a door opener goes on into the Upper City");
    f.wing.tries = 1;
    f.wing.lastTryAt = 990;
    Expect(BrdCoreFragmentGuildNext(f) == BrdCoreFragmentGuildStep::WaitChain,
           "the brain is given its time to take the chain");
    f.wing.tries = 3;
    f.wing.lastTryAt = 0;
    Expect(BrdCoreFragmentGuildNext(f) == BrdCoreFragmentGuildStep::Leave,
           "three chains the brain did not take: the run leaves cleared");

    f = Cleared(rogue, true);
    f.visitOver = true;
    Expect(BrdCoreFragmentGuildNext(f) == BrdCoreFragmentGuildStep::Leave,
           "the chest was visited: the run is not sent on again");
    f = Cleared(rogue, true);
    f.wing.brainMask = 0x7FE00u;
    f.wing.credited = 0x7FFFFu;
    Expect(BrdCoreFragmentGuildNext(f) == BrdCoreFragmentGuildStep::Leave,
           "the Upper City is cleared too: the run leaves");

    Expect(BrdCoreFragmentGuildNext(Cleared(Run9230(), false)) == BrdCoreFragmentGuildStep::Leave,
           "run 9230: nobody opens the doors, so it leaves as it did");
    std::vector<BrdCoreFragmentMember> none = rogue;
    none[1].holdsQuest = false;
    Expect(BrdCoreFragmentGuildNext(Cleared(none, true)) == BrdCoreFragmentGuildStep::Leave,
           "a guild run with no holder is not sent on");
}

void TheEndNamesEveryMiss()
{
    BrdCoreFragmentReach reach;
    reach.detentionDone = true;
    std::vector<std::string> lines =
        BrdCoreFragmentEndLines(Run9230(), BrdCoreFragmentClock{}, reach);
    Expect(lines == std::vector<std::string>{
                        "core fragment: Dreadlox skipped (no attunement quest)",
                        "core fragment: Blingz skipped (nobody in the party opens the "
                        "Shadowforge doors)",
                        "core fragment: Grumbles skipped (no attunement quest)",
                        "core fragment: Bongo skipped (no attunement quest)",
                        "core fragment: Everymon skipped (no attunement quest)"},
           "run 9230 says one line per member, and the holder's says why");

    std::vector<BrdCoreFragmentMember> const outside = {Member("Oz", true, 0, false)};
    auto why = [&](bool detention, bool doors, bool tomb)
    {
        BrdCoreFragmentReach r;
        r.detentionDone = detention;
        r.doorsOpen = doors;
        r.tombDone = tomb;
        std::vector<std::string> const said =
            BrdCoreFragmentEndLines(outside, BrdCoreFragmentClock{}, r);
        return said.size() == 1 ? said[0] : std::string();
    };
    Expect(why(false, true, false) ==
               "core fragment: Oz skipped (the run ended before the Detention Block was cleared)",
           "a run that ended early says so, though its holder is out by then");
    Expect(why(true, true, false) ==
               "core fragment: Oz skipped (the run ended before the Tomb of the Seven was done)",
           "a run that stopped in the Upper City says so");
    Expect(why(true, true, true) ==
               "core fragment: Oz skipped (the run ended before the chest was opened)",
           "a run that ended past the tomb says so");

    std::vector<BrdCoreFragmentMember> const nobody = {Member("Zug", false, 0), Member("Oz", true, 1)};
    Expect(BrdCoreFragmentEndLines(nobody, BrdCoreFragmentClock{}, reach).empty(),
           "a run whose holders all carry the fragment owes no line");

    BrdCoreFragmentClock begun;
    begun.started = true;
    begun.settled = {"Oz"};
    std::vector<BrdCoreFragmentMember> const visited = {Member("Zug", false, 0), Member("Oz", true, 0),
                                                        Member("Uzza", true, 0)};
    reach.tombDone = true;
    lines = BrdCoreFragmentEndLines(visited, begun, reach);
    Expect(lines == std::vector<std::string>{
                        "core fragment: Uzza skipped (the run ended before the chest was opened)"},
           "after a visit began, only the holder whose turn never ended is still owed a line");
}

void TheGuildRunIsWired()
{
    std::string const src = Read("src/mod_overseer.cpp");
    std::size_t const drive = src.find("    bool DriveGuildRun(GuildRun& run, std::time_t now)");
    std::size_t const end = src.find("    void DriveGuildRunAdoptions(std::time_t now)", drive);
    Expect(drive != std::string::npos && end != std::string::npos, "the guild run's drive exists");
    std::size_t const waits = src.find("GuildRunClearedLootWaits(loot)", drive);
    std::size_t const chain = src.find("StepGuildRunUpperCity(run, now)", drive);
    std::size_t const over =
        src.find("EndGuildRun(run, OverseerDecisions::GuildRunVerdictWord(verdict), why, now);",
                 drive);
    Expect(waits < chain && chain < over && over < end,
           "a cleared guild run asks for the Upper City after the loot and before it ends");
    std::size_t const visit = src.find("StepGuildRunCoreFragment(run, regrouping, now)", drive);
    std::size_t const ladder = src.find("StepGuildRunStall(run, poll, regrouping, now, why)", drive);
    Expect(visit < ladder && ladder < end, "the visit is asked before the stall ladder");
    std::size_t const ends = src.find("    void EndGuildRun(GuildRun& run,");
    std::size_t const said = src.find("SayBrdCoreFragmentEnd(run.coreFragment", ends);
    Expect(ends != std::string::npos && said != std::string::npos &&
               said < src.find("\n    }\n", ends),
           "every guild run's end names each holder's miss");
    std::size_t const family = src.find("    void EndRunAndDecide(DungeonRunCoordinatorState& coord,");
    Expect(family != std::string::npos &&
               src.find("SayBrdCoreFragmentEnd(coord.brdCoreFragment", family) <
                   src.find("CloseRun(runId, outcome, reason);", family),
           "and so does every family run's");
}

void TheAdapterWiresIt()
{
    std::string const src = Read("src/mod_overseer.cpp");
    Expect(src.find("#include \"overseer_brd_core_fragment.h\"") != std::string::npos,
           "the adapter includes the rules");
    std::size_t const step = src.find("bool StepBrdCoreFragment(DungeonRunCoordinatorState& coord,");
    Expect(step != std::string::npos, "the Core Fragment step exists");
    Expect(src.find("D::BrdCoreFragmentWanters(D::BRD_MAP_ID, party)", step) != std::string::npos &&
               src.find("D::BrdCoreFragmentNext(facts, before)", step) != std::string::npos,
           "it asks the wanters and the walk from the rules");
    Expect(src.find("p->GetQuestStatus(questId)", step) != std::string::npos &&
               src.find("{D::BRD_ATTUNE_CORE_ALLIANCE, D::BRD_ATTUNE_CORE_HORDE}", step) !=
                   std::string::npos &&
               src.find("p->GetItemCount(D::BRD_CORE_FRAGMENT)", step) != std::string::npos,
           "it reads both attunement quests and the fragment off each member");
    std::size_t const spawn = src.find("BrdShrineSpot const* BrdCoreFragmentSpawn()");
    Expect(spawn != std::string::npos &&
               src.find("sObjectMgr->GetAllGOData()", spawn) != std::string::npos &&
               src.find("data.id != OverseerDecisions::BRD_CORE_FRAGMENT_CHEST", spawn) !=
                   std::string::npos,
           "the chest position is the world database's spawn of the chest");
    Expect(src.find("NoteChestOpen(turn, chest->GetGUID())", step) != std::string::npos &&
               src.find("DriveChestOpen(session, opener, chest->GetGUID())", step) !=
                   std::string::npos &&
               src.find("DriveGameObjectUse(session, chest->GetGUID())", step) !=
                   std::string::npos,
           "the member opens the chest as a client does and the opener takes the loot");
    Expect(src.find("EscortToward(member->GetName(), aim.str(), \"THE CORE FRAGMENT CHEST\"",
                    step) != std::string::npos,
           "the party is escorted to the chest");
    Expect(src.find("D::BrdCoreFragmentLine(", step) != std::string::npos,
           "each member's line is the rules' line");
    std::size_t const end = src.find("    // BLACKROCK DEPTHS' UPPER CITY (overseer_brd_wing.h", step);
    Expect(end != std::string::npos && src.find("AddQuestAndCheckCompletion", step) > end &&
               src.find("RewardQuest", step) > end && src.find("StoreNewItem", step) > end,
           "the module turns nothing in and grants nothing: the item is the chest's loot");

    std::size_t const hook = src.find("StepBrdCoreFragment(coord, members, leader, clearingNow)");
    std::size_t const held = src.find(
        "HoldClearingClock(coord, OverseerDecisions::ClearingClock::HeldCoreFragmentChest,", hook);
    Expect(hook != std::string::npos && held != std::string::npos,
           "CLEARING on map 230 asks the chest step and holds the clearing clock");
    Expect(std::string(ClearingClockHoldReason(ClearingClock::HeldCoreFragmentChest))
                   .find("Core Fragment") != std::string::npos,
           "the held clock says why");
}

}  // namespace

int main()
{
    TheWanters();
    TheSkipReasonsAndLines();
    TheReach();
    TheVisit();
    TheBounds();
    AFightAtTheChestIsWaitedOut();
    TheTombComesFirst();
    TheGuildRunAsksToo();
    TheEndNamesEveryMiss();
    TheAdapterWiresIt();
    TheGuildRunIsWired();
    if (failures)
    {
        std::fprintf(stderr, "%d Core Fragment check(s) failed\n", failures);
        return 1;
    }
    std::printf("test_brd_core_fragment: ok\n");
    return 0;
}
