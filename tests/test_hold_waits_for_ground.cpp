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
 * THE SECOND STOP. The travel drive also stops a walk, when every bearing toward
 * the aim is refused. It did so without the question, and the same leader fell
 * out of the world five times in one hour on one errand. It asks the same rule
 * now.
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
using OverseerDecisions::RefusedWalk;
using OverseerDecisions::RefusedWalkStep;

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

// The text from `start` up to `end`, empty when either is missing.
std::string Between(std::string const& text, std::string const& start, std::string const& end)
{
    std::size_t const from = text.find(start);
    std::size_t const to = from == std::string::npos ? from : text.find(end, from);
    return to == std::string::npos ? std::string() : text.substr(from, to - from + end.size());
}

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
    std::string const reader = Between(text, "static OverseerDecisions::HoldGroundFacts WalkGround(", "\n    }\n");
    Check("a passenger and a flyer are not walking",
          reader.find("!who->GetTransport() && !who->GetVehicle() && !who->CanFly()") !=
              std::string::npos);
    Check("the hold reads the ground by it",
          before.find("WalkGround(who)") != std::string::npos);
}

// The travel drive refused the next step of a walk that runs over nothing.
void ARefusedWalkIsShort()
{
    constexpr float FURTHEST = 60.f;
    auto step = [](RefusedWalk& walk, HoldGroundFacts const& facts, float x, int64_t after)
    { return RefusedWalkStep(walk, facts, x, 0.f, FURTHEST, LIMITS, START + after); };

    RefusedWalk walk;
    Check("in the rock: the walk runs on", step(walk, InTheRock(), 0.f, 0) == HoldGroundVerdict::Wait);
    Check("and on, a second later", step(walk, InTheRock(), 7.f, 1) == HoldGroundVerdict::Wait);
    HoldGroundFacts ground = InTheRock();
    ground.floorFound = true;
    Check("the first ground stops it, in the middle of the walk",
          step(walk, ground, 14.f, 2) == HoldGroundVerdict::Place && walk.wait.since == 0);

    RefusedWalk mesh;
    step(mesh, InTheRock(), 0.f, 0);
    HoldGroundFacts polygon = InTheRock();
    polygon.onNavmesh = true;
    Check("so does the first navmesh", step(mesh, polygon, 7.f, 1) == HoldGroundVerdict::Place);

    RefusedWalk far;
    int seconds = 0;
    HoldGroundVerdict last = HoldGroundVerdict::Wait;
    for (; seconds < 400 && last == HoldGroundVerdict::Wait; ++seconds)
        last = step(far, InTheRock(), 7.f * seconds, seconds);
    Check("sixty yards of nothing are the end, not 2,335",
          last == HoldGroundVerdict::PlaceOverdue && 7.f * (seconds - 1) == 63.f);
    Check("and the next walk is measured from its own start",
          step(far, InTheRock(), 500.f, 500) == HoldGroundVerdict::Wait);

    RefusedWalk old;
    step(old, InTheRock(), 0.f, 0);
    Check("an old refusal is forgotten and its start with it",
          step(old, InTheRock(), 5000.f, 3600) == HoldGroundVerdict::Wait && old.x == 5000.f);

    RefusedWalk slow;
    step(slow, InTheRock(), 0.f, 0);
    int64_t t = 0;
    do
        last = step(slow, InTheRock(), 1.f, t += 30);
    while (last == HoldGroundVerdict::Wait && t < 4000);
    Check("one that gets nowhere ends at the holds' limit",
          last == HoldGroundVerdict::PlaceOverdue && t == 1800);

    RefusedWalk still;
    HoldGroundFacts standing = InTheRock();
    standing.walking = false;
    Check("nothing carries it: stopped as before", step(still, standing, 0.f, 0) == HoldGroundVerdict::Place);
}

// The travel drive's stop on a refused step.
void TheRefusedStepAsksToo()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::string const stopper = Between(text, "static void StopRefusedWalk(", "\n    }\n");
    std::size_t const asked = stopper.find("OverseerDecisions::RefusedWalkStep(");
    std::size_t const guard =
        stopper.find("if (onGround != OverseerDecisions::HoldGroundVerdict::Wait)", asked);
    std::size_t const cleared = stopper.find("bot->GetMotionMaster()->Clear();", guard);
    std::size_t const stopped = stopper.find("bot->StopMoving();", cleared);
    std::size_t const closed = stopper.find("\n        }\n", stopped);
    Check("a refused step asks for ground before it stops the walk",
          asked != std::string::npos && guard != std::string::npos);
    Check("and stops it only when the answer is not to wait",
          cleared != std::string::npos && stopped != std::string::npos &&
              closed != std::string::npos);
    Check("nothing stops the walk before the question",
          stopper.find("StopMoving()") == stopped + 5 && stopper.find("->Clear()") > guard);
    Check("the rpg mover is taken off either way",
          stopper.find("rpgInfo.ChangeToIdle()", closed) != std::string::npos &&
              stopper.find("\"-new rpg\"", closed) != std::string::npos);
    Check("it reads the ground the way the hold does",
          stopper.find("WalkGround(bot)") != std::string::npos);

    std::string const watch = Between(text, "static void WatchRefusedWalk(", "\n    }\n");
    std::size_t const same = watch.find("bot->movespline->GetId() != walk->second.splineId");
    std::size_t const again = watch.find("StopRefusedWalk(bot, botAI);");
    Check("the watch asks again, and only about the refused walk",
          same != std::string::npos && again != std::string::npos && same < again);
    std::size_t const called = text.find("WatchRefusedWalk(bot);");
    Check("once a second, beside the airborne guard",
          called != std::string::npos && called < text.find("if (GuardAirborne(name, bot))") &&
              text.find("if (GuardAirborne(name, bot))") - called < 600);
    std::size_t const held = text.find("OverseerDecisions::FootingHeld(state.footing);\n            RefusedWalks().erase(bot->GetName());");
    Check("a proved step ends the refusal", held != std::string::npos);
}

}  // namespace

int main()
{
    WhereAHoldIsPlaced();
    NobodyWaitsForEver();
    AnotherWalkIsAnotherWait();
    TheFinderWaitsToo();
    TheAdapterAsksFirst();
    ARefusedWalkIsShort();
    TheRefusedStepAsksToo();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("hold waits for ground: all checks passed\n");
    return EXIT_SUCCESS;
}
