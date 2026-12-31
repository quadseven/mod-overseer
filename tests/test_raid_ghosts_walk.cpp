/*
 * A wiped raid's ghosts walk back whoever is sick, and the spirit healer does
 * not take them on the way (#2079).
 *
 * WHAT THIS FILE PROTECTS:
 *
 *   1. ONE SICK MEMBER HOLDS BACK THE RETURN INSIDE, NOT THE WALK. The ghosts go
 *      to the door; nobody is knocked through it until the sickness ends.
 *   2. EVERY SEAT'S GHOST IS KEPT FROM THE HEALER while the run walks it, and
 *      while the others still fight, but not for ever.
 *   3. THE ADAPTER KEEPS THE WHOLE RAID, not the family's five.
 *
 * It compiles src/overseer_decisions.cpp and this file and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

using OverseerDecisions::RaidKeepsGhostFromHealer;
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

RaidRunFacts OneSickAndThirtyNineGhosts()
{
    RaidRunFacts facts;
    facts.ordered = true;
    facts.headStreaming = true;
    facts.headAlive = false;
    facts.headInside = false;
    facts.inWorld = 40;
    facts.ghosts = 39;
    facts.livingOutside = 1;
    facts.membersSick = true;
    facts.wipes = 1;
    facts.lastWipeAt = 1000;
    facts.now = 1045;
    return facts;
}

void TheGhostsWalkPastTheSick()
{
    RaidRunFacts facts = OneSickAndThirtyNineGhosts();
    RaidRunStep const walk = StepRaidRun(RaidRunPhase::Recover, facts);
    Check("the run stays in RECOVER", walk.phase == RaidRunPhase::Recover);
    Check("the ghosts walk", walk.runBack);
    Check("the sick member does not", !walk.seatsToDoor && !walk.aimStaging && !walk.aimDoor);
    Check("and nobody goes in", !walk.knockMembers && !walk.knockHead);

    facts.membersSick = false;
    RaidRunStep const well = StepRaidRun(RaidRunPhase::Recover, facts);
    Check("once nobody is sick they go in", well.runBack && well.knockMembers);

    facts = OneSickAndThirtyNineGhosts();
    facts.ghosts = 0;
    Check("no ghosts, no walk", !StepRaidRun(RaidRunPhase::Recover, facts).runBack);
    facts = OneSickAndThirtyNineGhosts();
    facts.headStreaming = false;
    Check("no head who may lead, no walk", !StepRaidRun(RaidRunPhase::Recover, facts).runBack);
}

void TheHealerWaits()
{
    // goes on, run-back, clearing, combat inside
    Check("a walked ghost is kept", RaidKeepsGhostFromHealer(true, true, false, false));
    Check("one released while the others fight is kept",
          RaidKeepsGhostFromHealer(true, false, true, true));
    Check("the fight won, the healer has it",
          !RaidKeepsGhostFromHealer(true, false, true, false));
    Check("past its window the healer has it",
          !RaidKeepsGhostFromHealer(false, true, false, false) &&
              !RaidKeepsGhostFromHealer(false, false, true, true));
    Check("a raid that neither walks nor clears keeps nobody",
          !RaidKeepsGhostFromHealer(true, false, false, true));
}

// A ghost the walk cannot bring to the door must not lie dead for ever.
void TheKeepingEnds()
{
    using namespace OverseerDecisions;
    std::time_t const t0 = 1000000;
    RaidGhostWalk stuck;
    RaidGhostWalkSeen(stuck, 0.f, 0.f, 0.f, t0);
    RaidGhostWalkBegins(stuck, t0);
    Check("kept while the window runs, past the healer's 48 seconds",
          RaidKeepsGhostFromHealer(RaidGhostWalkGoesOn(stuck, t0 + 49), true, false, false));
    Check("kept as long as a sickness can last",
          RaidKeepsGhostFromHealer(RaidGhostWalkGoesOn(stuck, t0 + 10 * 60), true, false, false));
    Check("one that gets nowhere is the healer's after fifteen minutes",
          !RaidKeepsGhostFromHealer(RaidGhostWalkGoesOn(stuck, t0 + RAID_RUNBACK_WAIT_SECONDS),
                                    true, false, false));
    RaidGhostWalk walking = stuck;
    walking.markedAt = t0 + RAID_GHOST_WALK_CEILING_SECONDS;
    Check("and one that still walks, after forty-five",
          !RaidKeepsGhostFromHealer(
              RaidGhostWalkGoesOn(walking, t0 + RAID_GHOST_WALK_CEILING_SECONDS), true, false,
              false));
}

std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    std::size_t const end = start == std::string::npos ? start : text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

void TheAdapterKeepsTheWholeRaid()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    std::string const keep = Body(text, "    void KeepRaidGhosts(");
    Check("the keeper asks the decision",
          keep.find("RaidKeepsGhostFromHealer(") != std::string::npos);
    Check("for every seat of the group",
          keep.find("group->GetFirstMember()") != std::string::npos &&
              keep.find("roster") == std::string::npos);
    Check("a ghost without a clock is not kept",
          keep.find("since != _raidGhostSince.end() &&") != std::string::npos);
    std::size_t const cleared = text.find("_raidRunBackGhosts.clear();");
    std::size_t const kept = text.find("KeepRaidGhosts(group, door, step, facts.insideCombat);");
    Check("on every poll, after the list is emptied",
          cleared != std::string::npos && kept != std::string::npos && cleared < kept);
    Check("the healer's drive still reads the list",
          text.find("if (_raidRunBackGhosts.count(name))") != std::string::npos);
}
}  // namespace

int main()
{
    TheGhostsWalkPastTheSick();
    TheHealerWaits();
    TheKeepingEnds();
    TheAdapterKeepsTheWholeRaid();
    if (failures)
        return EXIT_FAILURE;
    std::printf("test_raid_ghosts_walk: ok\n");
    return EXIT_SUCCESS;
}
