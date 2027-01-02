/*
 * A short loss of the head's game client does not cost the raid a whole wait.
 *
 * When the head's client drops in CLEAR, the run goes to RECOVER and, once he is
 * back, to HOLD. That HOLD is needed: his followers are pointed at him again and
 * the raid gathers and rests. But it also waited for every raider outside, and
 * one who was already outside before the client dropped made it last its full
 * five minutes.
 *
 * WHAT THIS FILE PROTECTS:
 *
 *   1. After a client loss HOLD still settles, fights, raises the dead and
 *      rests, and then clears without waiting for raiders outside. They are
 *      still walked to the door.
 *   2. A raid that is short inside waits as before.
 *   3. Every other HOLD waits as before, and a wipe, a ghost or a head who
 *      really stands outside makes it an ordinary one.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>

using OverseerDecisions::RAID_HOLD_SETTLE_SECONDS;
using OverseerDecisions::RaidClientLossRegroup;
using OverseerDecisions::RaidRunFacts;
using OverseerDecisions::RaidRunPhase;
using OverseerDecisions::RaidRunStep;
using OverseerDecisions::StepRaidRun;

namespace
{

int failures = 0;

void Check(char const* what, bool held)
{
    if (held)
        return;
    ++failures;
    std::printf("FAIL %s\n", what);
}

// The head back inside, 38 of a 40-raid with him, two alive outside.
RaidRunFacts TwoOutside()
{
    RaidRunFacts facts;
    facts.ordered = true;
    facts.headStreaming = true;
    facts.raidFormed = true;
    facts.headInside = true;
    facts.headAlive = true;
    facts.inWorld = 40;
    facts.inside = 38;
    facts.insideAlive = 38;
    facts.livingOutside = 2;
    facts.heldSeconds = RAID_HOLD_SETTLE_SECONDS;
    return facts;
}

// What a poll sees while the head's client is gone: no head, so no raid either.
RaidRunFacts ClientGone()
{
    RaidRunFacts facts;
    facts.ordered = true;
    return facts;
}

void TheRaidClearsWithoutThoseOutside()
{
    RaidRunFacts facts = TwoOutside();
    Check("an ordinary HOLD waits for the two outside",
          StepRaidRun(RaidRunPhase::Hold, facts).phase == RaidRunPhase::Hold);

    facts.clientLossRegroup = true;
    RaidRunStep const step = StepRaidRun(RaidRunPhase::Hold, facts);
    Check("after a client loss it clears", step.phase == RaidRunPhase::Clear);
    Check("and arms the dungeon brain", step.armClear);
    Check("and the two are still walked to the door", step.seatsToDoor && step.knockMembers);
}

void TheRestOfHoldStands()
{
    RaidRunFacts facts = TwoOutside();
    facts.clientLossRegroup = true;

    RaidRunFacts settling = facts;
    settling.heldSeconds = RAID_HOLD_SETTLE_SECONDS - 1;
    Check("it settles first",
          StepRaidRun(RaidRunPhase::Hold, settling).phase == RaidRunPhase::Hold);

    RaidRunFacts fighting = facts;
    fighting.insideCombat = true;
    Check("it waits out a fight",
          StepRaidRun(RaidRunPhase::Hold, fighting).phase == RaidRunPhase::Hold);

    RaidRunFacts dead = facts;
    dead.insideAlive = 37;
    dead.insideDead = 1;
    Check("it waits for the dead inside",
          StepRaidRun(RaidRunPhase::Hold, dead).phase == RaidRunPhase::Hold);

    RaidRunFacts resting = facts;
    resting.insideResting = 1;
    Check("it waits for the raid to rest",
          StepRaidRun(RaidRunPhase::Hold, resting).phase == RaidRunPhase::Hold);

    RaidRunFacts shortRaid = facts;
    shortRaid.inside = 12;
    shortRaid.insideAlive = 12;
    shortRaid.livingOutside = 28;
    Check("a raid short inside waits for those outside",
          StepRaidRun(RaidRunPhase::Hold, shortRaid).phase == RaidRunPhase::Hold);
}

void OnlyAClientLossIsRemembered()
{
    RaidRunFacts const gone = ClientGone();
    RaidRunStep const lost = StepRaidRun(RaidRunPhase::Clear, gone);
    Check("the loss takes CLEAR to RECOVER", lost.phase == RaidRunPhase::Recover);
    Check("and is remembered", RaidClientLossRegroup(false, RaidRunPhase::Clear, lost, gone));
    Check("while he is away",
          RaidClientLossRegroup(true, RaidRunPhase::Recover,
                                StepRaidRun(RaidRunPhase::Recover, gone), gone));

    RaidRunFacts const back = TwoOutside();
    RaidRunStep const hold = StepRaidRun(RaidRunPhase::Recover, back);
    Check("his return takes RECOVER to HOLD", hold.phase == RaidRunPhase::Hold);
    Check("and is still remembered",
          RaidClientLossRegroup(true, RaidRunPhase::Recover, hold, back));
    Check("but never made up", !RaidClientLossRegroup(false, RaidRunPhase::Recover, hold, back));

    RaidRunStep clear;
    clear.phase = RaidRunPhase::Clear;
    Check("CLEAR forgets it", !RaidClientLossRegroup(true, RaidRunPhase::Hold, clear, back));

    RaidRunFacts wiped = TwoOutside();
    wiped.insideAlive = 0;
    wiped.insideDead = 38;
    Check("a wipe is no client loss",
          !RaidClientLossRegroup(true, RaidRunPhase::Recover,
                                 StepRaidRun(RaidRunPhase::Recover, wiped), wiped));

    RaidRunFacts ghost = TwoOutside();
    ghost.ghosts = 1;
    Check("nor is a raid with a ghost to fetch",
          !RaidClientLossRegroup(true, RaidRunPhase::Recover,
                                 StepRaidRun(RaidRunPhase::Recover, ghost), ghost));

    RaidRunFacts outside = TwoOutside();
    outside.headInside = false;
    Check("nor a head who stands outside with his client",
          !RaidClientLossRegroup(false, RaidRunPhase::Clear,
                                 StepRaidRun(RaidRunPhase::Clear, outside), outside) &&
              !RaidClientLossRegroup(true, RaidRunPhase::Recover,
                                     StepRaidRun(RaidRunPhase::Recover, outside), outside));
}

}  // namespace

int main()
{
    TheRaidClearsWithoutThoseOutside();
    TheRestOfHoldStands();
    OnlyAClientLossIsRemembered();
    if (failures)
        return EXIT_FAILURE;
    std::printf("a client loss regroups without waiting for raiders outside\n");
    return EXIT_SUCCESS;
}
