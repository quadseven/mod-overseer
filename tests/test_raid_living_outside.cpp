/*
 * A living raider outside the door is walked back in (#1753).
 *
 * After a wipe the run releases the dead and walks every ghost back to the
 * door. A raider who is not a ghost when it gets outside is walked by nothing:
 * one the spirit healer raised at the graveyard (the Resurrection Sickness hold
 * in RECOVER exists because this happens), a ghost past its run-back window that
 * the ordinary revival raised there, or a seat ENTER went in without. ASSEMBLE's
 * seat walk ends at ENTER, the family follow cannot cross into a raid map, and
 * HOLD only waits for such a raider before it clears without it. So every wipe
 * shrank the raid by whoever came back alive.
 *
 * WHAT THIS FILE PROTECTS:
 *
 *   1. RECOVER walks the living outside to the door, with the head inside or
 *      outside, whenever it walks the ghosts.
 *   2. HOLD and CLEAR walk them too, without a phase change, and not once every
 *      encounter is done.
 *   3. NOTHING WALKS WHEN THE RUN-BACK WOULD NOT: no head client, the
 *      Resurrection Sickness hold, an attempt the wipe rule ended, an order
 *      that is gone. And nothing walks when nobody living is outside.
 *
 * It compiles src/overseer_decisions.cpp and this file and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using OverseerDecisions::RAID_HOLD_COMBAT_CEILING_SECONDS;
using OverseerDecisions::RAID_HOLD_SETTLE_SECONDS;
using OverseerDecisions::RAID_HOLD_WAIT_SECONDS;
using OverseerDecisions::RaidRunFacts;
using OverseerDecisions::RaidRunPhase;
using OverseerDecisions::RaidRunPhaseName;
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

void CheckPhase(char const* what, RaidRunPhase got, RaidRunPhase want)
{
    if (got == want)
        return;
    ++failures;
    std::printf("FAIL %s: expected '%s', got '%s'\n", what, RaidRunPhaseName(want),
                RaidRunPhaseName(got));
}

// A streaming, living head inside, settled, with 30 of a 40-raid inside and
// alive, and 10 alive outside: raised at the graveyard after a wipe.
RaidRunFacts TenRaisedOutside()
{
    RaidRunFacts facts;
    facts.ordered = true;
    facts.headStreaming = true;
    facts.raidFormed = true;
    facts.headInside = true;
    facts.headAlive = true;
    facts.inWorld = 40;
    facts.inside = 30;
    facts.insideAlive = 30;
    facts.livingOutside = 10;
    facts.heldSeconds = RAID_HOLD_SETTLE_SECONDS;
    facts.wipes = 1;
    facts.lastWipeAt = 1000;
    facts.now = 1000 + 1200;
    return facts;
}

void RecoverWalksTheLivingOutsideBack()
{
    // The head crossed back in; ten were raised at the graveyard and the
    // ghosts still walking keep RECOVER.
    RaidRunFacts facts = TenRaisedOutside();
    facts.ghosts = 5;
    RaidRunStep const headIn = StepRaidRun(RaidRunPhase::Recover, facts);
    CheckPhase("ghosts still walking keep RECOVER", headIn.phase, RaidRunPhase::Recover);
    Check("RECOVER walks the ghosts", headIn.runBack);
    Check("and the living outside, to the door", headIn.seatsToDoor);
    Check("where the knock takes them in", headIn.knockMembers);

    // The head is outside too, alive, walking back to the door.
    facts = TenRaisedOutside();
    facts.headInside = false;
    facts.inside = 29;
    facts.insideAlive = 29;
    facts.livingOutside = 10;
    RaidRunStep const headOut = StepRaidRun(RaidRunPhase::Recover, facts);
    CheckPhase("a head outside is RECOVER", headOut.phase, RaidRunPhase::Recover);
    Check("the head walks to the staging point", headOut.aimStaging);
    Check("and the living outside walk to the door with him", headOut.seatsToDoor);

    // At the door, waiting to cross last.
    facts.headAssembled = true;
    RaidRunStep const atDoor = StepRaidRun(RaidRunPhase::Recover, facts);
    Check("the living outside are still walked while the head waits at the door",
          atDoor.seatsToDoor);

    // A ghost head being walked back, the living raised beside the graveyard.
    facts = TenRaisedOutside();
    facts.headInside = false;
    facts.headAlive = false;
    facts.inside = 0;
    facts.insideAlive = 0;
    facts.ghosts = 30;
    RaidRunStep const ghostHead = StepRaidRun(RaidRunPhase::Recover, facts);
    Check("a ghost head's run-back walks the living outside too", ghostHead.seatsToDoor);
}

void HoldAndClearWalkThemWithoutAPhaseChange()
{
    RaidRunFacts facts = TenRaisedOutside();
    RaidRunStep const back = StepRaidRun(RaidRunPhase::Recover, facts);
    CheckPhase("no ghost left is HOLD", back.phase, RaidRunPhase::Hold);
    Check("and HOLD walks the living outside to the door", back.seatsToDoor);

    RaidRunStep const holding = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("members still outside hold HOLD", holding.phase, RaidRunPhase::Hold);
    Check("and are walked, not only waited for", holding.seatsToDoor);

    // 30 of 40 are fewer than eight in ten: past the ordinary wait the raid still
    // holds for them, up to the ceiling (mod-overseer#2058).
    facts.heldSeconds = RAID_HOLD_WAIT_SECONDS;
    RaidRunStep const shortOfTen = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("ten outside hold HOLD past the wait", shortOfTen.phase, RaidRunPhase::Hold);
    Check("and are still walked", shortOfTen.seatsToDoor);

    facts.heldSeconds = RAID_HOLD_COMBAT_CEILING_SECONDS;
    RaidRunStep const waited = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("after the ceiling the raid clears with whoever is in", waited.phase,
               RaidRunPhase::Clear);
    Check("and the ones still outside keep walking in", waited.seatsToDoor);

    RaidRunStep const clearing = StepRaidRun(RaidRunPhase::Clear, facts);
    CheckPhase("CLEAR holds CLEAR", clearing.phase, RaidRunPhase::Clear);
    Check("and walks the living outside to the door", clearing.seatsToDoor);
    Check("with the brain still armed", clearing.armClear);

    // The head dead inside with the raid standing: the phase holds, and the
    // living outside are still walked in.
    facts = TenRaisedOutside();
    facts.headAlive = false;
    facts.insideAlive = 29;
    facts.insideDead = 1;
    RaidRunStep const headDead = StepRaidRun(RaidRunPhase::Clear, facts);
    CheckPhase("CLEAR holds with the head dead", headDead.phase, RaidRunPhase::Clear);
    Check("and the living outside are walked in", headDead.seatsToDoor);

    facts = TenRaisedOutside();
    facts.cleared = true;
    RaidRunStep const done = StepRaidRun(RaidRunPhase::Clear, facts);
    Check("nobody is walked into a cleared raid", !done.seatsToDoor);
}

void NothingWalksWhenTheRunBackWouldNot()
{
    RaidRunFacts facts = TenRaisedOutside();
    facts.livingOutside = 0;
    facts.inside = 40;
    facts.insideAlive = 40;
    Check("nobody outside, nothing walked",
          !StepRaidRun(RaidRunPhase::Hold, facts).seatsToDoor);
    Check("in CLEAR either", !StepRaidRun(RaidRunPhase::Clear, facts).seatsToDoor);

    facts = TenRaisedOutside();
    facts.headStreaming = false;
    Check("no head client, no walk in HOLD",
          !StepRaidRun(RaidRunPhase::Hold, facts).seatsToDoor);
    Check("or in CLEAR", !StepRaidRun(RaidRunPhase::Clear, facts).seatsToDoor);
    facts.headInside = false;
    Check("or in RECOVER", !StepRaidRun(RaidRunPhase::Recover, facts).seatsToDoor);

    facts = TenRaisedOutside();
    facts.ghosts = 5;
    facts.membersSick = true;
    RaidRunStep const sick = StepRaidRun(RaidRunPhase::Recover, facts);
    CheckPhase("the sickness hold is RECOVER", sick.phase, RaidRunPhase::Recover);
    Check("and walks nobody in while it holds", !sick.seatsToDoor && !sick.knockMembers);
    Check("while the ghosts walk to the door (#2079)", sick.runBack);

    // A second wipe at the same place inside 600 s ends the attempt.
    facts = TenRaisedOutside();
    facts.insideAlive = 0;
    facts.insideDead = 30;
    facts.headAlive = false;
    facts.samePlace = true;
    facts.now = facts.lastWipeAt + 60;
    RaidRunStep const ended = StepRaidRun(RaidRunPhase::Clear, facts);
    CheckPhase("a repeat wipe ends the attempt", ended.phase, RaidRunPhase::Idle);
    Check("and walks nobody to the door", !ended.seatsToDoor);

    facts = TenRaisedOutside();
    facts.attemptEnding = true;
    Check("an attempt still letting go walks nobody",
          !StepRaidRun(RaidRunPhase::Idle, facts).seatsToDoor);

    facts = TenRaisedOutside();
    facts.ordered = false;
    Check("an order that is gone walks nobody",
          !StepRaidRun(RaidRunPhase::Clear, facts).seatsToDoor);

    // Outside phases keep ASSEMBLE's own walk to the staging point.
    facts = TenRaisedOutside();
    facts.headInside = false;
    facts.inside = 0;
    facts.insideAlive = 0;
    RaidRunStep const assemble = StepRaidRun(RaidRunPhase::Assemble, facts);
    Check("ASSEMBLE walks seats to the staging point, not onto the door",
          assemble.aimSeats && !assemble.seatsToDoor);
}

}  // namespace

int main()
{
    RecoverWalksTheLivingOutsideBack();
    HoldAndClearWalkThemWithoutAPhaseChange();
    NothingWalksWhenTheRunBackWouldNot();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("a living raider outside is walked back to the door\n");
    return EXIT_SUCCESS;
}
