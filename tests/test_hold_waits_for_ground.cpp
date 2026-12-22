/*
 * A hold does not stop a walk that has nothing under it.
 *
 * THE FINDING, from the dev realm's log and death rows of 2026-12-22. A family
 * leader ran a straight line through the mountains south of Elwynn at 7 yards a
 * second. A regroup hold stopped it at 14:49:29 at (-8349.6, -215.7, 127.9) on
 * map 0. The module's own probes had just found no floor and no navmesh polygon
 * there. It died at 14:49:42 at z -527 (death 339676). A hearth hold did the
 * same at 14:53:15 (death 339681).
 *
 * THE RULE. A walking character with no floor within reach and no polygon is
 * not held yet. One that stands still is held at once, and no walk puts a hold
 * off for longer than the limit.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else. The second half
 * reads src/mod_overseer.cpp as text, because the adapter needs a core.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using OverseerDecisions::FinderGroundMember;
using OverseerDecisions::FinderGroundStep;
using OverseerDecisions::HoldGroundFacts;
using OverseerDecisions::HoldGroundLimits;
using OverseerDecisions::HoldGroundStep;
using OverseerDecisions::HoldGroundVerdict;
using OverseerDecisions::HoldGroundWait;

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

// The adapter's numbers: the airborne guard's ten yards, half an hour, five
// minutes.
constexpr HoldGroundLimits LIMITS{10.f, 1800, 300};
constexpr int64_t START = 1000000;

// What the module read at 14:49:29: moving, no floor, no polygon.
HoldGroundFacts InTheRock()
{
    HoldGroundFacts facts;
    facts.walking = true;
    return facts;
}

HoldGroundVerdict Once(HoldGroundFacts const& facts)
{
    HoldGroundWait wait;
    return HoldGroundStep(wait, facts, LIMITS, START);
}

void WhereAHoldIsPlaced()
{
    Check("walking through rock: not held yet", Once(InTheRock()) == HoldGroundVerdict::Wait);

    HoldGroundFacts standing = InTheRock();
    standing.walking = false;
    Check("standing in rock: held at once", Once(standing) == HoldGroundVerdict::Place);

    HoldGroundFacts road = InTheRock();
    road.floorFound = true;
    road.floorGap = 0.2f;
    Check("walking on a road: held", Once(road) == HoldGroundVerdict::Place);

    // A cave or a bridge the height probes do not see still has a polygon.
    HoldGroundFacts cave = InTheRock();
    cave.onNavmesh = true;
    Check("walking on the navmesh: held", Once(cave) == HoldGroundVerdict::Place);

    // Death 339676 passed z -500, so a floor that far down is not a footing.
    HoldGroundFacts plane = InTheRock();
    plane.floorFound = true;
    plane.floorGap = 627.9f;
    Check("a floor far below is no floor", Once(plane) == HoldGroundVerdict::Wait);
    plane.floorGap = 10.f;
    Check("a floor at the reach counts", Once(plane) == HoldGroundVerdict::Place);
}

void NobodyWaitsForEver()
{
    HoldGroundWait wait;
    HoldGroundVerdict last = HoldGroundVerdict::Wait;
    int64_t waited = 0;
    for (; waited < 4000; waited += 30)
    {
        last = HoldGroundStep(wait, InTheRock(), LIMITS, START + waited);
        if (last != HoldGroundVerdict::Wait)
            break;
    }
    Check("a walk with no end is held at the limit",
          last == HoldGroundVerdict::PlaceOverdue && waited == 1800);

    // The walk ends in the rock: the next question is answered with a hold.
    HoldGroundWait ends;
    HoldGroundStep(ends, InTheRock(), LIMITS, START);
    HoldGroundFacts stopped = InTheRock();
    stopped.walking = false;
    Check("the walk ends, the hold comes",
          HoldGroundStep(ends, stopped, LIMITS, START + 30) == HoldGroundVerdict::Place);
    Check("and the wait is over", ends.since == 0);
}

void AnotherWalkIsAnotherWait()
{
    // Asked once, then not for an hour. The old wait must not make the first
    // question about a new walk overdue.
    HoldGroundWait wait;
    HoldGroundStep(wait, InTheRock(), LIMITS, START);
    Check("an old wait is forgotten",
          HoldGroundStep(wait, InTheRock(), LIMITS, START + 3600) == HoldGroundVerdict::Wait);
    Check("and counts from the new walk", wait.since == START + 3600);
}

// Death 339812: queued for the finder with no ground under it, sent back to the
// same point sixteen seconds later, dead below z -500. Standing or walking is
// not known, and it makes no difference on the way back.
void TheFinderWaitsToo()
{
    FinderGroundMember grug{"Grug", true, InTheRock()};
    FinderGroundMember og{"Og", true, {}};
    og.ground.floorFound = true;
    og.ground.floorGap = 0.1f;

    HoldGroundWait wait;
    auto const first = FinderGroundStep(wait, {og, grug}, LIMITS.floorReachYards, START);
    Check("a member in the rock keeps the family out of the queue",
          first.step == HoldGroundVerdict::Wait && first.who == "Grug");

    HoldGroundWait standingWait;
    FinderGroundMember standing = grug;
    standing.ground.walking = false;
    Check("and so does one that stands there",
          FinderGroundStep(standingWait, {og, standing}, LIMITS.floorReachYards, START).step ==
              HoldGroundVerdict::Wait);

    FinderGroundMember arrived = grug;
    arrived.ground.floorFound = true;
    auto const now = FinderGroundStep(wait, {og, arrived}, LIMITS.floorReachYards, START + 20);
    Check("everybody has ground: the family is queued",
          now.step == HoldGroundVerdict::Place && now.who.empty() && wait.since == 0);

    FinderGroundMember rider = grug;
    rider.needsGround = false;
    Check("a member on a ship needs no ground",
          FinderGroundStep(wait, {og, rider}, LIMITS.floorReachYards, START).step ==
              HoldGroundVerdict::Place);

    HoldGroundWait bound;
    int64_t waited = 0;
    HoldGroundVerdict last = HoldGroundVerdict::Wait;
    for (; waited < 1000 && last == HoldGroundVerdict::Wait; waited += 5)
        last = FinderGroundStep(bound, {grug}, LIMITS.floorReachYards, START + waited).step;
    Check("after three minutes it is queued as it stands",
          last == HoldGroundVerdict::PlaceOverdue && waited - 5 == 180);
}

void TheAdapterAsksFirst()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::size_t const start = text.find("static bool HoldCharacterStill(Player* who");
    std::size_t const stop = text.find("who->StopMoving();", start);
    Check("the hold is found", start != std::string::npos && stop != std::string::npos);
    if (start == std::string::npos || stop == std::string::npos)
        return;
    std::string const before = text.substr(start, stop - start);
    std::size_t const asked = before.find("OverseerDecisions::HoldGroundStep(");
    std::size_t const refused = before.find("HoldGroundVerdict::Wait)", asked);
    std::size_t const answered = before.find("return false;", refused);
    std::size_t const strategies = before.find("botAI->ChangeStrategy(");
    Check("the ground is asked about before anything is stopped",
          asked != std::string::npos && refused != std::string::npos);
    Check("and a wait returns before a strategy is taken",
          answered != std::string::npos && strategies != std::string::npos &&
              answered < strategies);
    std::size_t const queue = text.find("if (FinderWaitsForGround(coord, leaderName, names, now))");
    Check("the finder asks for ground before it queues the family",
          queue != std::string::npos && queue < text.find("sLFGMgr->JoinLfg(leader,"));
    Check("a passenger and a flyer are not walking",
          before.find("!who->GetTransport() && !who->GetVehicle() && !who->CanFly()") !=
              std::string::npos);
}

}  // namespace

int main()
{
    WhereAHoldIsPlaced();
    NobodyWaitsForEver();
    AnotherWalkIsAnotherWait();
    TheFinderWaitsToo();
    TheAdapterAsksFirst();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("hold waits for ground: all checks passed\n");
    return EXIT_SUCCESS;
}
