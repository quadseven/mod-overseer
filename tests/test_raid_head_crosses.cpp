/*
 * A raid whose head stands on another continent crosses first, on a clock that
 * waits.
 *
 * The raid run gave its head nothing but a walk to a point on the door's map.
 * On any other map the travel drive refuses that point, so a head that started
 * across the sea stood there for the whole of ASSEMBLE, rested, and was given
 * the same walk again. The dungeon run has a crossing for its leader and his
 * family; the raid run uses it now.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else, except for the
 * reading of the adapter's own source at the end.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

using OverseerDecisions::CrossingAction;
using OverseerDecisions::GatheringCrossing;
using OverseerDecisions::RaidCrossingFacts;
using OverseerDecisions::RaidCrossingHoldsClock;
using OverseerDecisions::RaidCrossingOwnsHead;
using OverseerDecisions::RaidReadsCrossing;
using OverseerDecisions::RaidRunFacts;
using OverseerDecisions::RaidRunPhase;
using OverseerDecisions::RaidRunStep;
using OverseerDecisions::StepRaidRun;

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

// A raid assembling for a door on map 0 with its head on map 1.
RaidCrossingFacts Across()
{
    RaidCrossingFacts facts;
    facts.phase = RaidRunPhase::Assemble;
    facts.headReady = true;
    facts.headMap = 1;
    facts.doorMap = 0;
    return facts;
}

void WhenTheCrossingIsRead()
{
    Check("a head across the sea crosses while the raid assembles", RaidReadsCrossing(Across()));

    RaidCrossingFacts facts = Across();
    facts.headMap = 0;
    Check("a head on the door's map walks", !RaidReadsCrossing(facts));

    facts = Across();
    facts.dungeonOwns = true;
    Check("a dungeon run drives its own crossing", !RaidReadsCrossing(facts));

    facts = Across();
    facts.headReady = false;
    Check("a head who is dead, away or inside starts none", !RaidReadsCrossing(facts));

    for (RaidRunPhase const phase : {RaidRunPhase::Idle, RaidRunPhase::Form, RaidRunPhase::Restage,
                                     RaidRunPhase::Enter, RaidRunPhase::Clear})
    {
        facts = Across();
        facts.phase = phase;
        Check("only ASSEMBLE starts a crossing", !RaidReadsCrossing(facts));
    }
}

void WhatIsUnderWayIsFinished()
{
    RaidCrossingFacts facts = Across();
    facts.phase = RaidRunPhase::Restage;
    facts.underWay = true;
    Check("the raid's rest does not call off a walk to the berth", RaidReadsCrossing(facts));

    facts.phase = RaidRunPhase::Idle;
    Check("an order that is gone does", !RaidReadsCrossing(facts));

    facts.passengers = true;
    facts.originMap = 1;
    Check("nobody is left on a deck, whatever became of the order", RaidReadsCrossing(facts));

    facts.headMap = 0;
    facts.headCameByBoat = true;
    Check("and the landing is watched to its end", RaidReadsCrossing(facts));
}

// The meeting stone can summon him out of the middle of a crossing.
void AHeadWhoWasSummonedIsLeftAlone()
{
    RaidCrossingFacts facts = Across();
    facts.underWay = true;
    facts.passengers = true;
    facts.originMap = 1;
    facts.headMap = 0;
    Check("he is not held at the door for a boat he did not come by", !RaidReadsCrossing(facts));

    // Were it read all the same, no reading walks him to a berth again.
    OverseerDecisions::CrossingWorld world;
    world.originMap = 1;
    world.destinationMap = 0;
    world.transportFound = world.berthKnown = world.landingKnown = true;
    world.dwellLeftMs = 60000;
    OverseerDecisions::CrossingMember head;
    head.name = "Head";
    head.isLeader = true;
    head.readable = true;
    head.mapId = 0;
    OverseerDecisions::CrossingMember rider;
    rider.name = "Rider";
    rider.readable = true;
    OverseerDecisions::CrossingLimits const limits;
    for (unsigned const riderMap : {0u, 1u})
        for (bool const aboard : {false, true})
            for (bool const docked : {false, true})
            {
                rider.mapId = riderMap;
                rider.aboard = aboard;
                world.dockedAtDestination = docked && riderMap == 0;
                world.dockedAtOrigin = docked && riderMap == 1;
                CrossingAction const action =
                    OverseerDecisions::ReadCrossing(world, {head, rider}, limits).action;
                Check("a head at the door is walked to no berth and no deck",
                      action == CrossingAction::Refuse || action == CrossingAction::Disembark ||
                          action == CrossingAction::Done);
            }
}

void WhoHasTheHeadAndTheClock()
{
    Check("a moving crossing has both", RaidCrossingOwnsHead(GatheringCrossing::CrossHeld) &&
                                            RaidCrossingHoldsClock(GatheringCrossing::CrossHeld));
    Check("past its budget it keeps the head and the clock runs",
          RaidCrossingOwnsHead(GatheringCrossing::CrossTimed) &&
              !RaidCrossingHoldsClock(GatheringCrossing::CrossTimed));
    Check("a family split at the berth is not aimed at the door either",
          RaidCrossingOwnsHead(GatheringCrossing::Ended) &&
              !RaidCrossingHoldsClock(GatheringCrossing::Ended));
    Check("ashore the walk to the door starts on a fresh clock",
          !RaidCrossingOwnsHead(GatheringCrossing::Landed) &&
              RaidCrossingHoldsClock(GatheringCrossing::Landed));
    Check("a refused crossing has neither", !RaidCrossingOwnsHead(GatheringCrossing::Gather) &&
                                                !RaidCrossingHoldsClock(GatheringCrossing::Gather));
}

RaidRunFacts Assembling()
{
    RaidRunFacts facts;
    facts.ordered = true;
    facts.headStreaming = true;
    facts.headAlive = true;
    facts.raidFormed = true;
    facts.inWorld = 10;
    facts.awayOnOtherMap = 5;
    facts.heldSeconds = 60;
    return facts;
}

void TheHeadIsNotSentWhereHeCannotWalk()
{
    RaidRunFacts facts = Assembling();
    RaidRunStep step = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("on the door's map he walks", step.phase == RaidRunPhase::Assemble && step.aimStaging);

    facts.headOffDoorMap = true;
    step = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("on another map he gets no door aim", !step.aimStaging && step.aimSeats);
    Check("and the log says that nothing takes him there",
          std::string(step.why).find("no crossing takes him") != std::string::npos);

    facts.headCrosses = true;
    step = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("a crossing keeps its aim and the raid waits",
          step.phase == RaidRunPhase::Assemble && !step.aimStaging && step.aimSeats);
    Check("and the log says so", std::string(step.why).find("cross") != std::string::npos);

    // Landed on the door's map, some of the family still on the deck.
    facts.headOffDoorMap = false;
    Check("he is not walked off while the crossing has him",
          !StepRaidRun(RaidRunPhase::Assemble, facts).aimStaging);
}

void TheWaitStillEnds()
{
    RaidRunFacts facts = Assembling();
    facts.headOffDoorMap = true;
    facts.headCrosses = true;
    facts.heldSeconds = OverseerDecisions::RaidAssembleWaitSeconds(facts.awayOnOtherMap);
    Check("a crossing past its budget does not hold the raid for ever",
          StepRaidRun(RaidRunPhase::Assemble, facts).phase == RaidRunPhase::Restage);

    facts = Assembling();
    facts.headOffDoorMap = true;
    facts.heldSeconds = OverseerDecisions::RAID_HEAD_RESTAGE_WAIT_SECONDS;
    RaidRunStep const step = StepRaidRun(RaidRunPhase::Restage, facts);
    Check("after the rest the raid assembles without an aim he cannot walk",
          step.phase == RaidRunPhase::Assemble && !step.aimStaging);
}

std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

bool Has(std::string const& text, char const* words)
{
    return text.find(words) != std::string::npos;
}

void TheAdapterAsksForIt()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::string const loop = Body(text, "    void DriveDungeonRun()\n");
    std::size_t const run = loop.find("DriveDungeonRunFor(roster->family");
    std::size_t const cross = loop.find("DriveRaidCrossing(*roster");
    std::size_t const leftOver = loop.find("ReleaseUnreadCrossingHold(");
    Check("the raid's crossing is read after the family's own run and before a hold "
          "nobody read is let go",
          run != std::string::npos && cross != std::string::npos &&
              leftOver != std::string::npos && run < cross && cross < leftOver);

    std::string const drive = Body(text, "    void DriveRaidCrossing(");
    Check("it is the dungeon run's own crossing", Has(drive, "DriveCampaignCrossing("));
    Check("no teleport and no summon in it",
          !drive.empty() && !Has(drive, "TeleportTo") && !Has(drive, "Summon"));

    std::string const end = Body(text, "    void EndRaidCrossing(");
    Check("a crossing let go leaves no passengers behind it for a drive to wait on",
          Has(end, "coord.crossingPassengers = false;"));

    std::string const seats = Body(text, "    void DriveRaidSeatWalks(");
    Check("a family member that crosses with its head gets no walk of its own",
          Has(seats, "_raidCrossers.count(name)"));
    std::string const holds = Body(text, "    bool RaidAssembleHolds(");
    Check("and may catch up with him", Has(holds, "_raidCrossers.count(name)"));
}

}  // namespace

int main()
{
    WhenTheCrossingIsRead();
    WhatIsUnderWayIsFinished();
    AHeadWhoWasSummonedIsLeftAlone();
    WhoHasTheHeadAndTheClock();
    TheHeadIsNotSentWhereHeCannotWalk();
    TheWaitStillEnds();
    TheAdapterAsksForIt();
    if (failures)
        return EXIT_FAILURE;
    std::printf("PASS a raid's head crosses the sea first\n");
    return EXIT_SUCCESS;
}
