/*
 * A raid's ghost walks back to the door by the step the living take (#1573).
 *
 * The core's own path to the Molten Core door ends 40 yards short of it, and a
 * straight finish from there leads into the lava lake. The living are given
 * GroundedStep, which knows the walkway; the ghosts were given a plain move to
 * the door. And a ghost's fifteen minutes ran from the moment it was seen
 * released, also while nothing walked it, and ended a ghost that was still
 * getting along its way.
 */
#include "overseer_decisions.h"

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

using OverseerDecisions::RaidGhostWalk;
using OverseerDecisions::RaidGhostWalkBegins;
using OverseerDecisions::RaidGhostWalkGoesOn;
using OverseerDecisions::RaidGhostWalkSeen;
using OverseerDecisions::RAID_GHOST_WALK_CEILING_SECONDS;
using OverseerDecisions::RAID_GHOST_WALK_GAIN_YARDS;
using OverseerDecisions::RAID_GHOST_WALK_IDLE_SECONDS;
using OverseerDecisions::RAID_RUNBACK_WAIT_SECONDS;

namespace
{
int failures = 0;

void Check(char const* what, bool ok)
{
    std::cout << (ok ? "ok   " : "FAIL ") << what << "\n";
    failures += ok ? 0 : 1;
}

constexpr std::time_t T0 = 1000000;

void TheWindow()
{
    RaidGhostWalk ghost;
    RaidGhostWalkSeen(ghost, 0.f, 0.f, 0.f, T0);
    RaidGhostWalkBegins(ghost, T0);
    Check("a ghost that stands still is walked inside its window",
          RaidGhostWalkGoesOn(ghost, T0 + RAID_RUNBACK_WAIT_SECONDS - 1));
    Check("and is the ordinary revival's after it",
          !RaidGhostWalkGoesOn(ghost, T0 + RAID_RUNBACK_WAIT_SECONDS));
}

void TheWindowBeginsWithTheWalk()
{
    RaidGhostWalk ghost;
    RaidGhostWalkSeen(ghost, 0.f, 0.f, 0.f, T0);
    std::time_t const begins = T0 + 600;
    RaidGhostWalkBegins(ghost, begins);
    Check("ten minutes in which nothing walked it are not taken off",
          RaidGhostWalkGoesOn(ghost, begins + RAID_RUNBACK_WAIT_SECONDS - 1));
    RaidGhostWalkBegins(ghost, begins + 600);
    Check("and the walk begins once, not on every poll",
          !RaidGhostWalkGoesOn(ghost, begins + RAID_RUNBACK_WAIT_SECONDS));

    RaidGhostWalk never;
    RaidGhostWalkSeen(never, 0.f, 0.f, 0.f, T0);
    Check("a ghost that nothing ever walks is let go too",
          !RaidGhostWalkGoesOn(never, T0 + RAID_RUNBACK_WAIT_SECONDS));
}

void AGhostThatGetsAlongGoesOn()
{
    // Half a yard a second: slower than any ghost, and past its window on the way.
    RaidGhostWalk slow;
    RaidGhostWalkSeen(slow, 0.f, 0.f, 0.f, T0);
    RaidGhostWalkBegins(slow, T0);
    long ended = 0;
    for (long s = 5; s <= RAID_GHOST_WALK_CEILING_SECONDS + 60 && !ended; s += 5)
    {
        RaidGhostWalkSeen(slow, 0.5f * s, 0.f, 0.f, T0 + s);
        if (!RaidGhostWalkGoesOn(slow, T0 + s))
            ended = s;
    }
    Check("a ghost that still gets along is walked past its window, up to the ceiling",
          ended == RAID_GHOST_WALK_CEILING_SECONDS);

    // It gets along for twenty minutes, then stands.
    RaidGhostWalk stops;
    RaidGhostWalkSeen(stops, 0.f, 0.f, 0.f, T0);
    RaidGhostWalkBegins(stops, T0);
    for (long s = 5; s <= 1200; s += 5)
        RaidGhostWalkSeen(stops, 0.f, 2.f * s, 0.f, T0 + s);
    Check("one that stopped is still walked for a while",
          RaidGhostWalkGoesOn(stops, T0 + 1200 + RAID_GHOST_WALK_IDLE_SECONDS / 2));
    RaidGhostWalkSeen(stops, 0.f, 2400.f, 0.f, T0 + 1200 + RAID_GHOST_WALK_IDLE_SECONDS);
    Check("and then let go", !RaidGhostWalkGoesOn(stops, T0 + 1200 + RAID_GHOST_WALK_IDLE_SECONDS));

    RaidGhostWalk mills;
    RaidGhostWalkSeen(mills, 0.f, 0.f, 0.f, T0);
    RaidGhostWalkBegins(mills, T0);
    for (long s = 5; s <= RAID_RUNBACK_WAIT_SECONDS; s += 5)
        RaidGhostWalkSeen(mills, (s / 5) % 2 ? RAID_GHOST_WALK_GAIN_YARDS - 1.f : 0.f, 0.f, 0.f,
                          T0 + s);
    Check("one that mills about on the spot does not get along",
          !RaidGhostWalkGoesOn(mills, T0 + RAID_RUNBACK_WAIT_SECONDS));
}

// A ghost stuck on the way is let go to the spirit healer. The healer's walk then
// moves it, and those yards are not the raid's: they do not begin the walk again.
void OnceLetGoItStaysLetGo()
{
    RaidGhostWalk stuck;
    RaidGhostWalkSeen(stuck, 0.f, 0.f, 0.f, T0);
    RaidGhostWalkBegins(stuck, T0);
    std::time_t const over = T0 + RAID_RUNBACK_WAIT_SECONDS;
    for (std::time_t now = T0 + 5; now < over; now += 5)
        RaidGhostWalkSeen(stuck, 0.f, 0.f, 0.f, now);
    Check("it is walked up to the end of its window", RaidGhostWalkGoesOn(stuck, over - 1));
    RaidGhostWalkSeen(stuck, 0.f, 0.f, 0.f, over);
    Check("and let go there", !RaidGhostWalkGoesOn(stuck, over));
    RaidGhostWalkSeen(stuck, RAID_GHOST_WALK_GAIN_YARDS + 10.f, 0.f, 0.f, over + 10);
    Check("forty yards toward the healer do not take it back",
          !RaidGhostWalkGoesOn(stuck, over + 10));
    RaidGhostWalkBegins(stuck, over + 15);
    Check("nor does a second begin", !RaidGhostWalkGoesOn(stuck, over + 15));

    // A poll that comes late finds a ghost that got along meanwhile: it goes on.
    RaidGhostWalk late;
    RaidGhostWalkSeen(late, 0.f, 0.f, 0.f, T0);
    RaidGhostWalkBegins(late, T0);
    RaidGhostWalkSeen(late, 500.f, 0.f, 0.f, over + 5);
    Check("one that got along between two late polls goes on", RaidGhostWalkGoesOn(late, over + 5));
}

void TheStepIsTheLivingOnes()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::size_t const begin = text.find("    unsigned WalkRaidGhostsBack(");
    std::size_t const end = text.find("RAID_RUNBACK_POINT_ID = 0;", begin);
    Check("the ghosts' walk is found in the source",
          begin != std::string::npos && end != std::string::npos);
    if (begin == std::string::npos || end == std::string::npos)
        return;
    std::string const walk = text.substr(begin, end - begin);
    std::size_t const step = walk.find("GroundedStep(member, want, step)");
    std::size_t const refused = walk.find("AimOnMoltenCoreWalkway(");
    std::size_t const move = walk.find("->MovePoint(");
    Check("a ghost asks for the grounded step before it is moved",
          step != std::string::npos && move != std::string::npos && step < move);
    Check("and at the walkway a refused step moves nobody",
          refused != std::string::npos && step < refused && refused < move);
    Check("no move goes straight to the door's trigger",
          walk.find("MovePoint(RAID_RUNBACK_POINT_ID, trigger->x") == std::string::npos);
    Check("and nothing puts the ghost down anywhere",
          walk.find("TeleportTo") == std::string::npos &&
              walk.find("NearTeleportTo") == std::string::npos);
}
}  // namespace

int main()
{
    TheWindow();
    TheWindowBeginsWithTheWalk();
    AGhostThatGetsAlongGoesOn();
    OnceLetGoItStaysLetGo();
    TheStepIsTheLivingOnes();
    std::cout << (failures ? "FAILED\n" : "all good\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
