/*
 * A dungeon run the family has no room for (#429).
 *
 * This compiles against the pure decision file and nothing from AzerothCore.
 *
 * WHAT THIS PINS, AND WHY EACH CASE IS HERE RATHER THAN BEING OBVIOUS. The
 * measured defect was not the arithmetic - "is anybody at or below the floor"
 * was already right - it was that the question had only one answer and could
 * only be asked from a place where that answer was already too late. Two
 * consecutive runs into map 189 opened and were evacuated six and eight seconds
 * later with nothing credited, each spending a slot of a twenty-five run
 * campaign, because the check ran only against members already on the instance
 * map and the drive that empties a bag is stood down whenever the coordinator
 * is not IDLE. So the cases below are mostly about WHERE the family is standing
 * and what that means, not about the comparison.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using OverseerDecisions::DungeonBagPressure;
using OverseerDecisions::DungeonCampaignAfterRun;
using OverseerDecisions::DungeonCampaignProgress;
using OverseerDecisions::DungeonRunBagPressure;
using OverseerDecisions::DungeonRunEnteredTheInstance;
using OverseerDecisions::DungeonRunExitOutcome;
using OverseerDecisions::DungeonRunTrailingFailures;

namespace
{

int failures = 0;

char const* Word(DungeonBagPressure pressure)
{
    switch (pressure)
    {
        case DungeonBagPressure::None:     return "None";
        case DungeonBagPressure::HoldOut:  return "HoldOut";
        case DungeonBagPressure::Evacuate: return "Evacuate";
    }
    return "?";
}

void Check(char const* what, DungeonBagPressure got, DungeonBagPressure want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, want %s\n", what, Word(got), Word(want));
    ++failures;
}

void CheckWord(char const* what, char const* got, char const* want)
{
    if (std::string(got) == want)
        return;
    std::printf("FAIL %s: got '%s', want '%s'\n", what, got, want);
    ++failures;
}

void CheckBool(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, want %s\n", what, got ? "true" : "false",
                want ? "true" : "false");
    ++failures;
}

void CheckTrue(char const* what, bool got)
{
    CheckBool(what, got, true);
}

void CheckCount(char const* what, unsigned got, unsigned want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %u, want %u\n", what, got, want);
    ++failures;
}

// The town trip's own floor, which is the number this decision must be handed.
// Written out here rather than included, because TownTripLimits lives on the
// adapter's constant and the point of the parameter is that the two agree.
constexpr unsigned FLOOR = 3;

void AFamilyWithRoomIsNeverTouched()
{
    Check("everybody comfortable, outside",
          DungeonRunBagPressure({20, 14, 31, 9, 27}, FLOOR, false, false),
          DungeonBagPressure::None);
    Check("everybody comfortable, inside",
          DungeonRunBagPressure({20, 14, 31, 9, 27}, FLOOR, true, false),
          DungeonBagPressure::None);
    // One slot above the floor is above the floor. The comparison is "at or
    // below", and a member with four free slots can still pick things up.
    Check("one above the floor",
          DungeonRunBagPressure({4, 4, 4, 4, 4}, FLOOR, false, false),
          DungeonBagPressure::None);
}

void NobodyCommittedMeansTheRunSimplyDoesNotOpen()
{
    // THE CASE THAT DID NOT EXIST BEFORE #429. This is the whole defect: the
    // old check could only be reached once somebody was already inside, so a
    // family that could not loot had no answer except to walk in and walk out
    // again.
    Check("one member at the floor, nobody inside",
          DungeonRunBagPressure({20, 3, 31, 9, 27}, FLOOR, false, false),
          DungeonBagPressure::HoldOut);
    Check("one member at zero, nobody inside",
          DungeonRunBagPressure({20, 0, 31, 9, 27}, FLOOR, false, false),
          DungeonBagPressure::HoldOut);
    Check("everybody full, nobody inside",
          DungeonRunBagPressure({0, 0, 0, 0, 0}, FLOOR, false, false),
          DungeonBagPressure::HoldOut);
}

void SomebodyInsideMeansTheOnlyWayOutIsTheDoor()
{
    // The answer this check always gave, kept: bags genuinely do fill DURING a
    // run, and that is the case the evacuation was built for.
    Check("one member at the floor, party inside",
          DungeonRunBagPressure({20, 3, 31}, FLOOR, true, false),
          DungeonBagPressure::Evacuate);
    Check("one member at zero, party inside",
          DungeonRunBagPressure({0}, FLOOR, true, false),
          DungeonBagPressure::Evacuate);
}

void ARunAlreadyWalkingToTheDoorIsNeverReDecided()
{
    // EXIT is the only thing that closes a run row and counts it. Answering
    // anything but None while it owns the party would leave a row 'active'
    // inside a dungeon with nobody walking anybody out, which is the stranding
    // shape the whole coordinator exists to end. Asked FIRST, so it holds
    // whatever else is true.
    Check("leaving, party inside, bags full",
          DungeonRunBagPressure({0, 0}, FLOOR, true, true),
          DungeonBagPressure::None);
    Check("leaving, nobody inside yet, bags full",
          DungeonRunBagPressure({0, 0}, FLOOR, false, true),
          DungeonBagPressure::None);
    Check("leaving, plenty of room",
          DungeonRunBagPressure({40}, FLOOR, true, true),
          DungeonBagPressure::None);
}

void AMemberNOBODYCouldReadIsUnknownAndNotFull()
{
    // The caller contributes no entry for a member that does not resolve to a
    // live character, the same rule TownNeed::present already states. An empty
    // list is a poll that learned nothing, and standing a campaign down on
    // that would stop a run every time the family is mid-relog.
    Check("nobody readable, outside",
          DungeonRunBagPressure({}, FLOOR, false, false),
          DungeonBagPressure::None);
    Check("nobody readable, inside",
          DungeonRunBagPressure({}, FLOOR, true, false),
          DungeonBagPressure::None);
    // And a partial reading decides on what it CAN see: four readable members
    // with room say nothing about the fifth that is logged out.
    Check("four readable, all with room",
          DungeonRunBagPressure({20, 14, 31, 9}, FLOOR, false, false),
          DungeonBagPressure::None);
}

void AFloorOfZeroIsStillARealBound()
{
    // Unlike the zero limits elsewhere in this file - a zero skip count, a zero
    // failure limit - zero here is not "unreadable, so do not act". A character
    // with zero free slots genuinely cannot pick anything up, so the question
    // is answerable and is answered.
    Check("zero floor, a member at zero",
          DungeonRunBagPressure({12, 0}, 0, false, false),
          DungeonBagPressure::HoldOut);
    Check("zero floor, a member at one",
          DungeonRunBagPressure({12, 1}, 0, false, false),
          DungeonBagPressure::None);
}

void TheFloorIsWhateverTheCallerHandsOver()
{
    // The parameter exists so the run's floor and the town trip's floor can be
    // the SAME number. It was 2 here and 3 there when this was measured, which
    // is a coordinator that would hold out for a trip the town drive did not
    // think was owed.
    Check("floor 2 lets three slots through",
          DungeonRunBagPressure({3}, 2, false, false),
          DungeonBagPressure::None);
    Check("floor 3 does not",
          DungeonRunBagPressure({3}, 3, false, false),
          DungeonBagPressure::HoldOut);
}

void AFloorNoTownPassCanLowerDoesNotHoldTheRunOut()
{
    // A member at the floor whose bags hold only kept items (nothing a vendor
    // buys) is not relieved by the trip the hold waits for, so the family was
    // held out of its dungeon for ever.
    Check("kept-items member at the floor, outside, no relief",
          DungeonRunBagPressure({20, 2, 31}, FLOOR, false, false, {true, false, true}),
          DungeonBagPressure::None);
    Check("same member, a vendor could help",
          DungeonRunBagPressure({20, 2, 31}, FLOOR, false, false, {true, true, true}),
          DungeonBagPressure::HoldOut);
    Check("one relievable member still holds",
          DungeonRunBagPressure({1, 2}, FLOOR, false, false, {true, false}),
          DungeonBagPressure::HoldOut);
    Check("relief not read: every member counts",
          DungeonRunBagPressure({20, 2, 31}, FLOOR, false, false),
          DungeonBagPressure::HoldOut);
    Check("inside, the old answer stands",
          DungeonRunBagPressure({20, 2, 31}, FLOOR, true, false, {true, false, true}),
          DungeonBagPressure::Evacuate);
}

// Grog on the dev realm, 2026-12-22 15:31:33 UTC: 3 free slots, a white shield
// kept for a guildmate and Wool Cloth kept for a quest, and a vendor visit that
// sold nothing. The guids are made up; the slots and the times are the log's.
void AVendorThatCouldNotHelpDoesNotHoldTheRunOut()
{
    using namespace OverseerDecisions;
    TownTripLimits const limits;
    time_t const visit = 1000000;
    TownNeed grog;
    grog.present = true;
    grog.freeBagSlots = 3;
    grog.sellable = {101, 102};
    FruitlessBagsMark const mark = NoteTownTripBags(
        grog, grog, 5000, 5000, CounterRole::Vendor, true, limits, visit, FruitlessBagsMark{});

    auto const door = [&](TownNeed const& need, FruitlessBagsMark const& its, time_t now,
                          bool inside, bool noWalk)
    {
        TownReliefFacts facts;
        facts.carriesSellable = !need.sellable.empty();
        facts.lastVisitFruitless = TownTripBagsFruitless(need, its, limits, now);
        facts.noSurvivableWalk = noWalk;
        return DungeonRunBagPressure({need.freeBagSlots, 20}, FLOOR, inside, false,
                                     {TownCanMakeRoom(facts), true});
    };

    Check("a vendor visit made no room: the run opens",
          door(grog, mark, visit + 60, false, false), DungeonBagPressure::None);
    Check("no vendor visit yet: the door waits",
          door(grog, FruitlessBagsMark{}, visit + 60, false, false),
          DungeonBagPressure::HoldOut);
    Check("inside, the mark changes nothing", door(grog, mark, visit + 60, true, false),
          DungeonBagPressure::Evacuate);

    TownNeed looted = grog;
    looted.freeBagSlots = 2;
    looted.sellable.push_back(103);
    Check("a new item with a price: the door waits again",
          door(looted, mark, visit + 60, false, false), DungeonBagPressure::HoldOut);
    // The town drive has to agree, or the door waits for a trip nobody makes.
    CheckTrue("and the town trip is owed again",
              PlanTownTrip({looted}, limits, limits.cooldownSeconds, false,
                           {TownTripBagsFruitless(looted, mark, limits, visit + 60)})
                  .go);
    CheckTrue("the new item is the one named",
              FirstStackSinceVisit(looted.sellable, mark) == 2);

    // Tork, the same day: a full bag, a Guild Tabard, and "the walk to every
    // one of them crosses ground it cannot survive".
    TownNeed tork = grog;
    tork.freeBagSlots = 0;
    tork.sellable = {201};
    Check("no vendor it can reach alive: the run opens",
          door(tork, FruitlessBagsMark{}, visit, false, true), DungeonBagPressure::None);
}

void TheDoorSaysWhoHoldsIt()
{
    using namespace OverseerDecisions;
    CheckTrue("the line names the member, the slots and the item",
              DoorBagHoldersText({{"Grog", 3, "Wool Cloth"}, {"Bork", 0, "Torn Hide"}}) ==
                  "'Grog' (3 free, a vendor would buy 'Wool Cloth'), "
                  "'Bork' (0 free, a vendor would buy 'Torn Hide')");
    CheckTrue("said at once", DoorBagLineDue(0, 1000000));
    CheckTrue("not on every poll", !DoorBagLineDue(1000000, 1000599));
    CheckTrue("said again after ten minutes", DoorBagLineDue(1000000, 1000600));
}

// The adapter needs a core, so its wiring is read as text.
void TheAdapterReadsTheMark()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    auto const has = [&text](char const* what) { return text.find(what) != std::string::npos; };
    CheckTrue("the door asks the town trip's own rule",
              has("facts.lastVisitFruitless = OverseerDecisions::TownTripBagsFruitless("));
    CheckTrue("a vendor search leaves its answer for the door",
              has("choice.verdict == OverseerDecisions::TravelTargetVerdict::EveryRouteIsLethal};"));
    CheckTrue("only a dungeon job searches for a vendor",
              has("ReadRunBags(FamilyPartyMembers(members, family),\n"
                  "                                                   IsDungeonJob(leaderJob))"));
    CheckTrue("the line names who holds the door",
              has("OverseerDecisions::DoorBagHoldersText(bags.holders)"));
}

void TheRowSaysEvacuatedRatherThanLeft()
{
    CheckWord("bags ended it", DungeonRunExitOutcome(false, false, true), "evacuated");
    CheckWord("nothing special", DungeonRunExitOutcome(false, false, false), "left");
    // The order is the priority, and the two older words keep theirs.
    CheckWord("stall outranks bags", DungeonRunExitOutcome(false, true, true), "stalled");
    CheckWord("proof outranks both", DungeonRunExitOutcome(true, true, true), "complete");
    CheckWord("proof outranks bags", DungeonRunExitOutcome(true, false, true), "complete");
    // Nine characters into the VARCHAR(16) the outcome column already is, so
    // this word needs no migration - the same argument 'complete' shipped on.
    CheckCount("fits the column",
               static_cast<unsigned>(std::string("evacuated").size()) <= 16u ? 1u : 0u, 1u);
}

void AnEvacuatedRunSpendsNoSlotOfTheCampaign()
{
    // THE SECOND HALF OF THE MEASURED DEFECT. `dungeon_runs_done` moved for a
    // run that killed nothing, so a campaign of twenty-five would have burned
    // itself out in about twenty minutes with an empty instance table behind
    // it.
    CheckBool("evacuated is not a run", DungeonRunEnteredTheInstance("evacuated"), false);

    DungeonCampaignProgress const p = DungeonCampaignAfterRun("evacuated", 1, 25, true);
    CheckBool("not counted", p.counted, false);
    CheckCount("no slot filled", p.runsDone, 0u);
    CheckCount("the same slot is still to be made", p.nextRunNumber, 1u);
    CheckBool("the campaign is not over", p.campaignOver, false);

    // A run that walked out on its own two feet was inside, but it was not
    // cleared. It must leave the campaign slot available for a real clear.
    DungeonCampaignProgress const left = DungeonCampaignAfterRun("left", 1, 25, true);
    CheckBool("'left' does not count", left.counted, false);
    CheckCount("'left' leaves slot 1", left.runsDone, 0u);
}

void EvacuationsStillCountTowardTheFailureStop()
{
    // Something has to bound a family whose bags never drain. A run that spends
    // no slot spends no campaign either, which is exactly the hole #225 warned
    // about when it took the slot away from staging failures, so 'evacuated'
    // joins the trailing-failure count for the same reason they did.
    CheckCount("three in a row",
               DungeonRunTrailingFailures({"evacuated", "evacuated", "evacuated"}), 3u);
    // ...and one run that actually happened resets the streak, counting back
    // from the newest.
    CheckCount("a real run in the middle stops the count",
               DungeonRunTrailingFailures({"evacuated", "complete", "evacuated"}), 1u);
    CheckCount("mixed with the pre-entry failures",
               DungeonRunTrailingFailures({"evacuated", "staging_failed", "left"}), 2u);
}

} // namespace

int main()
{
    AFamilyWithRoomIsNeverTouched();
    NobodyCommittedMeansTheRunSimplyDoesNotOpen();
    SomebodyInsideMeansTheOnlyWayOutIsTheDoor();
    ARunAlreadyWalkingToTheDoorIsNeverReDecided();
    AMemberNOBODYCouldReadIsUnknownAndNotFull();
    AFloorOfZeroIsStillARealBound();
    TheFloorIsWhateverTheCallerHandsOver();
    AFloorNoTownPassCanLowerDoesNotHoldTheRunOut();
    AVendorThatCouldNotHelpDoesNotHoldTheRunOut();
    TheDoorSaysWhoHoldsIt();
    TheAdapterReadsTheMark();
    TheRowSaysEvacuatedRatherThanLeft();
    AnEvacuatedRunSpendsNoSlotOfTheCampaign();
    EvacuationsStillCountTowardTheFailureStop();
    if (!failures)
        std::printf("a run the family has no room for does not open, and an evacuated "
                    "one spends no slot\n");
    return failures ? 1 : 0;
}
