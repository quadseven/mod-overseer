/*
 * The raid run inside the door (#640): HOLD, CLEAR and RECOVER, the stall
 * ladder, the wipe rule, when the dungeon brain may be armed on a raid map, and
 * the rows the run writes to the timeline.
 *
 * WHAT THIS FILE PROTECTS:
 *
 *   1. THE BRAIN IS ARMED ONLY IN CLEAR, and CLEAR is reached only through
 *      HOLD: a raid that is still gathering, eating or running back is never
 *      pulled for.
 *   2. HOLD IS BOUNDED BOTH WAYS. It settles before it clears, and it does not
 *      wait for ever on a straggler, a corpse, a drinker or a fight inside.
 *   3. A WIPE IS RECOVERED, NEVER ENDED. The dead are released only when nobody
 *      standing can raise them, the ghosts are walked back for a bounded while,
 *      and the head crosses last. No step of any phase releases the order.
 *   4. THE STALL LADDER REGROUPS BEFORE IT SKIPS, and has no rung that ends
 *      the run.
 *   5. THE TIMELINE WRITES EVERY STEP ONCE, and nothing for a poll that
 *      changed nothing.
 *
 * It compiles src/overseer_decisions.cpp and this file and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using OverseerDecisions::DungeonClearMayArmHere;
using OverseerDecisions::RAID_CLEAR_REGROUPS;
using OverseerDecisions::RAID_ENTER_WAIT_SECONDS;
using OverseerDecisions::RAID_HOLD_COMBAT_CEILING_SECONDS;
using OverseerDecisions::RAID_HOLD_SETTLE_SECONDS;
using OverseerDecisions::RAID_HOLD_WAIT_SECONDS;
using OverseerDecisions::RAID_RUNBACK_WAIT_SECONDS;
using OverseerDecisions::RAID_WIPE_PCT;
using OverseerDecisions::RaidClearStallAction;
using OverseerDecisions::RaidClearStallDecision;
using OverseerDecisions::RaidRunFacts;
using OverseerDecisions::RaidRunPhase;
using OverseerDecisions::RaidRunPhaseName;
using OverseerDecisions::RaidRunStep;
using OverseerDecisions::RaidTimelineEvents;
using OverseerDecisions::RaidTimelineSnapshot;
using OverseerDecisions::RaidWiped;
using OverseerDecisions::RunTimelineEvent;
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

void CheckString(char const* what, std::string const& got, std::string const& want)
{
    if (got == want)
        return;
    ++failures;
    std::printf("FAIL %s: expected '%s', got '%s'\n", what, want.c_str(), got.c_str());
}

void CheckPhase(char const* what, RaidRunPhase got, RaidRunPhase want)
{
    CheckString(what, RaidRunPhaseName(got), RaidRunPhaseName(want));
}

// A streaming, living head inside with the whole raid in, alive, rested and
// settled.
RaidRunFacts InsideReady()
{
    RaidRunFacts facts;
    facts.ordered = true;
    facts.headStreaming = true;
    facts.raidFormed = true;
    facts.headInside = true;
    facts.headAlive = true;
    facts.inWorld = 40;
    facts.inside = 40;
    facts.insideAlive = 40;
    facts.heldSeconds = RAID_HOLD_SETTLE_SECONDS;
    return facts;
}

// The raid wiped inside: everyone dead, the head among them.
RaidRunFacts Wiped()
{
    RaidRunFacts facts = InsideReady();
    facts.headAlive = false;
    facts.insideAlive = 0;
    facts.insideDead = 40;
    facts.heldSeconds = 0;
    return facts;
}

void TheNamesAreThePhases()
{
    OverseerDecisions::RaidDoor const* door = OverseerDecisions::RaidDoorFor("moltencore");
    Check("molten core names its playerbots fight strategy",
          door && std::string(door->fightStrategy) == "moltencore");
    CheckString("HOLD", RaidRunPhaseName(RaidRunPhase::Hold), "HOLD");
    CheckString("CLEAR", RaidRunPhaseName(RaidRunPhase::Clear), "CLEAR");
    CheckString("RECOVER", RaidRunPhaseName(RaidRunPhase::Recover), "RECOVER");
}

void HoldSettlesThenClearsAndArmsOnlyThere()
{
    RaidRunFacts facts = InsideReady();
    RaidRunStep const arrived = StepRaidRun(RaidRunPhase::Enter, facts);
    CheckPhase("crossing lands in HOLD", arrived.phase, RaidRunPhase::Hold);
    Check("never straight into CLEAR", !arrived.armClear);
    Check("HOLD prepares the raid", arrived.prepare);

    facts.heldSeconds = RAID_HOLD_SETTLE_SECONDS - 1;
    RaidRunStep const settling = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("a ready raid still settles first", settling.phase, RaidRunPhase::Hold);
    Check("unarmed while it settles", !settling.armClear);

    facts.heldSeconds = RAID_HOLD_SETTLE_SECONDS;
    RaidRunStep const ready = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("in, alive, rested and settled clears", ready.phase, RaidRunPhase::Clear);
    Check("and CLEAR arms the brain", ready.armClear);
    Check("with nothing walked or released", !ready.aimDoor && !ready.aimStaging &&
                                                 !ready.releaseDead && !ready.runBack);

    RaidRunStep const clearing = StepRaidRun(RaidRunPhase::Clear, facts);
    CheckPhase("CLEAR holds CLEAR", clearing.phase, RaidRunPhase::Clear);
    Check("and keeps the brain armed", clearing.armClear);
    Check("and does not stand it down", !clearing.standDown);

    facts.cleared = true;
    RaidRunStep const done = StepRaidRun(RaidRunPhase::Clear, facts);
    CheckPhase("a cleared raid stays in CLEAR for the operator", done.phase,
               RaidRunPhase::Clear);
    Check("with nothing left to arm", !done.armClear);
    Check("and the order is not released by the run itself", !done.release);

    Check("a raid map arms in CLEAR", DungeonClearMayArmHere(true, true));
    Check("and in no other phase", !DungeonClearMayArmHere(true, false));
}

void HoldWaitsForTheRaidButNotForEver()
{
    RaidRunFacts facts = InsideReady();
    facts.inside = 35;
    facts.insideAlive = 35;
    RaidRunStep const outside = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("members still outside hold", outside.phase, RaidRunPhase::Hold);
    Check("and are knocked through if at the door", outside.knockMembers);

    facts = InsideReady();
    facts.insideAlive = 38;
    facts.insideDead = 2;
    RaidRunStep const corpses = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("two corpses inside hold for the healers", corpses.phase, RaidRunPhase::Hold);
    Check("and are not released", !corpses.releaseDead);

    facts = InsideReady();
    facts.insideResting = 6;
    RaidRunStep const drinking = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("a raid still drinking holds", drinking.phase, RaidRunPhase::Hold);

    facts = InsideReady();
    facts.insideCombat = true;
    facts.heldSeconds = RAID_HOLD_WAIT_SECONDS;
    RaidRunStep const fighting = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("a fight at the entrance is never cleared into", fighting.phase,
               RaidRunPhase::Hold);

    facts = InsideReady();
    facts.inside = 34;
    facts.insideAlive = 32;
    facts.insideDead = 2;
    facts.insideResting = 5;
    facts.heldSeconds = RAID_HOLD_WAIT_SECONDS;
    RaidRunStep const waited = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("after the wait the raid clears with whoever is ready", waited.phase,
               RaidRunPhase::Clear);
    Check("armed", waited.armClear);
}

// A raid that would clear short waits longer (mod-overseer#2058). Five minutes
// used to end the wait for a raider outside, a corpse and a mage who drinks
// alike, so a head could pull with half the raid still at the door.
void AShortRaidWaitsAtTheEntrance()
{
    RaidRunFacts facts = InsideReady();
    facts.inside = 20;
    facts.insideAlive = 20;
    facts.livingOutside = 20;
    facts.heldSeconds = RAID_HOLD_WAIT_SECONDS;
    RaidRunStep const half = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("half the raid outside holds past the wait", half.phase, RaidRunPhase::Hold);
    Check("unarmed", !half.armClear);
    Check("the ones outside are walked in meanwhile", half.seatsToDoor && half.knockMembers);
    Check("and it says whom it waits for",
          std::string(half.why).find("still outside") != std::string::npos);

    facts.inside = 32;
    facts.insideAlive = 31;
    facts.insideDead = 1;
    CheckPhase("31 of 40 alive inside is short", StepRaidRun(RaidRunPhase::Hold, facts).phase,
               RaidRunPhase::Hold);
    facts.insideAlive = 32;
    facts.insideDead = 0;
    CheckPhase("32 of 40 is enough", StepRaidRun(RaidRunPhase::Hold, facts).phase,
               RaidRunPhase::Clear);

    facts = InsideReady();
    facts.insideAlive = 25;
    facts.insideDead = 15;
    facts.heldSeconds = RAID_HOLD_WAIT_SECONDS;
    RaidRunStep const dead = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("all in but fifteen dead is short too", dead.phase, RaidRunPhase::Hold);
    Check("and it waits for their resurrection",
          std::string(dead.why).find("resurrected") != std::string::npos);

    // Bounded: a raider who never comes does not hold the others for ever.
    facts.heldSeconds = RAID_HOLD_COMBAT_CEILING_SECONDS - 1;
    CheckPhase("just under the ceiling a short raid still holds",
               StepRaidRun(RaidRunPhase::Hold, facts).phase, RaidRunPhase::Hold);
    facts.heldSeconds = RAID_HOLD_COMBAT_CEILING_SECONDS;
    RaidRunStep const past = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("at the ceiling it clears", past.phase, RaidRunPhase::Clear);
    Check("armed", past.armClear);
    Check("with the words that say the wait ran out",
          std::string(past.why).find("the wait at the entrance is over") != std::string::npos);

    // Resting alone never holds past the ordinary wait.
    facts = InsideReady();
    facts.insideResting = 40;
    facts.heldSeconds = RAID_HOLD_WAIT_SECONDS;
    CheckPhase("a raid that only drinks clears after the wait",
               StepRaidRun(RaidRunPhase::Hold, facts).phase, RaidRunPhase::Clear);

    // An instance with nothing left to fight needs no raid.
    facts = InsideReady();
    facts.inside = 20;
    facts.insideAlive = 20;
    facts.cleared = true;
    facts.heldSeconds = RAID_HOLD_WAIT_SECONDS;
    CheckPhase("a cleared instance does not wait for more",
               StepRaidRun(RaidRunPhase::Hold, facts).phase, RaidRunPhase::Clear);

    // Five and ten keep their five minutes.
    for (unsigned const size : {5u, 10u})
    {
        facts = InsideReady();
        facts.inWorld = size;
        facts.inside = size / 2;
        facts.insideAlive = size / 2;
        facts.heldSeconds = RAID_HOLD_WAIT_SECONDS - 1;
        CheckPhase("a small party waits as before", StepRaidRun(RaidRunPhase::Hold, facts).phase,
                   RaidRunPhase::Hold);
        facts.heldSeconds = RAID_HOLD_WAIT_SECONDS;
        CheckPhase("and goes after five minutes as before",
                   StepRaidRun(RaidRunPhase::Hold, facts).phase, RaidRunPhase::Clear);
    }
}

// A combat flag that never clears must not hold the raid at the entrance for
// ever (#1759). Before the ceiling a fight holds HOLD exactly as it always has;
// from the ceiling on, HOLD clears and says the fight outlasted it.
void AFightAtTheEntranceHoldsOnlyUntilTheCeiling()
{
    Check("the combat ceiling is past the ordinary wait",
          RAID_HOLD_COMBAT_CEILING_SECONDS > RAID_HOLD_WAIT_SECONDS);

    RaidRunFacts facts = InsideReady();
    facts.insideCombat = true;
    facts.heldSeconds = RAID_HOLD_SETTLE_SECONDS - 1;
    RaidRunStep const settling = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("the settle still comes first", settling.phase, RaidRunPhase::Hold);
    Check("and says it is settling",
          std::string(settling.why).find("settles") != std::string::npos);

    facts.heldSeconds = RAID_HOLD_COMBAT_CEILING_SECONDS - 1;
    RaidRunStep const before = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("a fight just under the ceiling still holds", before.phase,
               RaidRunPhase::Hold);
    Check("and is not armed", !before.armClear);
    Check("and says something inside is fighting",
          std::string(before.why).find("fighting") != std::string::npos);

    facts.heldSeconds = RAID_HOLD_COMBAT_CEILING_SECONDS;
    RaidRunStep const past = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("a fight at the ceiling no longer holds the raid", past.phase,
               RaidRunPhase::Clear);
    Check("and the brain is armed", past.armClear);
    Check("and the order is not ended", !past.release);
    Check("and the reason names the ceiling",
          std::string(past.why).find("ceiling") != std::string::npos);

    facts.cleared = true;
    RaidRunStep const done = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("a cleared instance past the ceiling is CLEAR", done.phase,
               RaidRunPhase::Clear);
    Check("and is not armed again", !done.armClear);

    facts = InsideReady();
    facts.inside = 34;
    facts.insideAlive = 32;
    facts.insideDead = 2;
    facts.insideCombat = true;
    facts.heldSeconds = RAID_HOLD_COMBAT_CEILING_SECONDS;
    RaidRunStep const shortPast = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("stragglers and corpses do not hold past the ceiling either",
               shortPast.phase, RaidRunPhase::Clear);
}

void TheStallLadderRegroupsTwiceThenSkipsAndNeverEnds()
{
    Check("no stall, nothing", RaidClearStallDecision(false, 0, RAID_CLEAR_REGROUPS) ==
                                   RaidClearStallAction::Nothing);
    Check("first stall regroups", RaidClearStallDecision(true, 0, RAID_CLEAR_REGROUPS) ==
                                      RaidClearStallAction::Regroup);
    Check("second stall regroups", RaidClearStallDecision(true, 1, RAID_CLEAR_REGROUPS) ==
                                       RaidClearStallAction::Regroup);
    Check("third stall skips", RaidClearStallDecision(true, 2, RAID_CLEAR_REGROUPS) ==
                                   RaidClearStallAction::Skip);
    Check("the ladder has two regroups", RAID_CLEAR_REGROUPS == 2);

    RaidRunFacts facts = InsideReady();
    facts.stallRegroup = true;
    RaidRunStep const regroup = StepRaidRun(RaidRunPhase::Clear, facts);
    CheckPhase("a regroup goes back to HOLD", regroup.phase, RaidRunPhase::Hold);
    Check("and tells the brain to let go", regroup.standDown);
    Check("and is not armed", !regroup.armClear);
    Check("and does not end the order", !regroup.release);

    RaidRunStep const holding = StepRaidRun(RaidRunPhase::Hold, facts);
    Check("the stall flag means nothing outside CLEAR", !holding.standDown);
}

void AWipeIsTheBrainsNinetyPercent()
{
    RaidRunFacts facts = InsideReady();
    Check("nobody dead is no wipe", !RaidWiped(facts));
    facts.insideAlive = 0;
    facts.insideDead = 40;
    Check("nobody alive inside is a wipe", RaidWiped(facts));
    facts.insideAlive = 4;
    facts.insideDead = 36;
    Check("ninety percent dead and quiet is a wipe", RaidWiped(facts));
    facts.insideCombat = true;
    Check("but not while somebody is still fighting", !RaidWiped(facts));
    facts.insideCombat = false;
    facts.insideAlive = 5;
    facts.insideDead = 35;
    Check("eighty-seven percent is not", !RaidWiped(facts));
    facts.insideAlive = 0;
    facts.insideDead = 0;
    Check("an empty map is not a wipe", !RaidWiped(facts));
    Check("the brain's own number", RAID_WIPE_PCT == 90);
}

void AWipeIsRecoveredByRunningBack()
{
    RaidRunFacts facts = Wiped();
    RaidRunStep const wipe = StepRaidRun(RaidRunPhase::Clear, facts);
    CheckPhase("a wipe in CLEAR is RECOVER", wipe.phase, RaidRunPhase::Recover);
    Check("the brain is told to let go", wipe.standDown);
    Check("the dead are released", wipe.releaseDead);
    Check("the ghosts are walked back", wipe.runBack);
    Check("the order is not released", !wipe.release);
    Check("nothing is armed", !wipe.armClear);

    // The dead released: every ghost is outside now, the head among them.
    facts.headInside = false;
    facts.inside = 0;
    facts.insideDead = 0;
    facts.ghosts = 40;
    facts.heldSeconds = 30;
    RaidRunStep const running = StepRaidRun(RaidRunPhase::Recover, facts);
    CheckPhase("the run-back is RECOVER", running.phase, RaidRunPhase::Recover);
    Check("and still walks the ghosts", running.runBack);
    Check("and knocks whoever reaches the door", running.knockMembers);
    Check("with nothing left inside to release", !running.releaseDead);
    Check("and the brain already told once", !running.standDown);

    facts.headAssembled = true;
    facts.othersAssembled = 3;
    RaidRunStep const waits = StepRaidRun(RaidRunPhase::Recover, facts);
    Check("the head at the door waits for ghosts standing in it", !waits.knockHead);
    facts.othersAssembled = 0;
    RaidRunStep const crosses = StepRaidRun(RaidRunPhase::Recover, facts);
    Check("and crosses last", crosses.knockHead);
    Check("a ghost head is not aimed by the travel drive", !crosses.aimDoor);
    facts.othersAssembled = 3;
    facts.heldSeconds = RAID_ENTER_WAIT_SECONDS;
    Check("or when the wait at the door is over",
          StepRaidRun(RaidRunPhase::Recover, facts).knockHead);

    Check("a ghost is walked inside its window",
          OverseerDecisions::RaidGhostMayBeWalked(RAID_RUNBACK_WAIT_SECONDS - 1));
    Check("and left to the ordinary revival after it",
          !OverseerDecisions::RaidGhostMayBeWalked(RAID_RUNBACK_WAIT_SECONDS));

    // The head crossed first (raised at the entrance); the raid's ghosts are
    // still on their way. RECOVER holds until the last walked ghost is in.
    facts = InsideReady();
    facts.inside = 12;
    facts.insideAlive = 12;
    facts.ghosts = 28;
    facts.heldSeconds = 200;
    RaidRunStep const coming = StepRaidRun(RaidRunPhase::Recover, facts);
    CheckPhase("ghosts still walking keep RECOVER", coming.phase, RaidRunPhase::Recover);
    Check("and are still walked", coming.runBack);
    Check("with nobody released", !coming.releaseDead);
    Check("and nothing armed", !coming.armClear);

    // A ghost past its window counts no more: the run goes on without it.
    facts.ghosts = 0;
    RaidRunStep const onward = StepRaidRun(RaidRunPhase::Recover, facts);
    CheckPhase("no ghost left to walk is HOLD", onward.phase, RaidRunPhase::Hold);

    // The head back inside, raised by the core at the entrance, the raid
    // coming in behind him: HOLD again, and CLEAR only through it.
    facts = InsideReady();
    facts.inside = 30;
    facts.insideAlive = 30;
    facts.heldSeconds = 400;
    RaidRunStep const back = StepRaidRun(RaidRunPhase::Recover, facts);
    CheckPhase("back inside is HOLD, not CLEAR", back.phase, RaidRunPhase::Hold);
    Check("and unarmed", !back.armClear);
    Check("and prepared again", back.prepare);

    // A single ghost during HOLD or CLEAR (a death nobody raised) is walked
    // back too, without leaving the phase.
    facts = InsideReady();
    facts.ghosts = 1;
    RaidRunStep const clearing = StepRaidRun(RaidRunPhase::Clear, facts);
    CheckPhase("one ghost does not leave CLEAR", clearing.phase, RaidRunPhase::Clear);
    Check("but is walked back", clearing.runBack);
    facts.headStreaming = false;
    Check("unless the head has no client", !StepRaidRun(RaidRunPhase::Clear, facts).runBack);
}

void AHeadOutsideWithTheRaidStandingWalksBack()
{
    RaidRunFacts facts = InsideReady();
    facts.headInside = false;
    facts.inside = 39;
    facts.insideAlive = 39;
    RaidRunStep const out = StepRaidRun(RaidRunPhase::Clear, facts);
    CheckPhase("a head outside after the raid is in is RECOVER", out.phase,
               RaidRunPhase::Recover);
    Check("the living raid inside is not released", !out.releaseDead);
    Check("the head walks to the staging point", out.aimStaging);
    Check("the brain is told to let go", out.standDown);

    facts.headStreaming = false;
    RaidRunStep const noClient = StepRaidRun(RaidRunPhase::Recover, facts);
    CheckPhase("a head without a client holds RECOVER", noClient.phase,
               RaidRunPhase::Recover);
    Check("and nothing walks", !noClient.aimStaging && !noClient.aimDoor &&
                                   !noClient.runBack && !noClient.knockMembers &&
                                   !noClient.knockHead);
}

void AHeadDeadInsideIsLeftToTheHealers()
{
    RaidRunFacts facts = InsideReady();
    facts.headAlive = false;
    facts.insideAlive = 39;
    facts.insideDead = 1;
    RaidRunStep const dead = StepRaidRun(RaidRunPhase::Clear, facts);
    CheckPhase("CLEAR holds with the head dead and the raid standing", dead.phase,
               RaidRunPhase::Clear);
    Check("and nobody is released", !dead.releaseDead);
    Check("and the brain stays armed for the next tank", dead.armClear);

    RaidRunStep const holding = StepRaidRun(RaidRunPhase::Hold, facts);
    CheckPhase("HOLD waits for him", holding.phase, RaidRunPhase::Hold);
    Check("unarmed", !holding.armClear);
}

void AnEndedOrderStillReleasesFromInside()
{
    RaidRunFacts facts = InsideReady();
    facts.ordered = false;
    RaidRunStep const ended = StepRaidRun(RaidRunPhase::Clear, facts);
    CheckPhase("an ended order goes idle from CLEAR", ended.phase, RaidRunPhase::Idle);
    Check("and releases", ended.release);
}

void TheTimelineWritesEachStepOnce()
{
    RaidTimelineSnapshot idle;
    RaidTimelineSnapshot hold;
    hold.phase = "HOLD";
    hold.why = "the head is inside; the raid gathers at the entrance";
    hold.keyword = "moltencore";
    hold.bossesTotal = 10;

    std::vector<RunTimelineEvent> const nothing = RaidTimelineEvents(hold, hold);
    Check("a poll that changed nothing writes nothing", nothing.empty());

    RaidTimelineSnapshot enter = hold;
    enter.phase = "ENTER";
    std::vector<RunTimelineEvent> const arrived = RaidTimelineEvents(enter, hold);
    Check("a phase change is one row", arrived.size() == 1);
    if (arrived.size() == 1)
    {
        CheckString("kind", arrived[0].kind, "phase");
        CheckString("detail says both phases and why", arrived[0].detail,
                    "ENTER -> HOLD: the head is inside; the raid gathers at the entrance");
        CheckString("the keyword is the portal", arrived[0].portal, "moltencore");
        Check("the first attempt", arrived[0].runNumber == 1);
    }

    RaidTimelineSnapshot marked = hold;
    marked.mainTankMarked = true;
    std::vector<RunTimelineEvent> const tank = RaidTimelineEvents(hold, marked);
    Check("the main tank mark is one row", tank.size() == 1 && tank[0].kind == "main_tank");

    RaidTimelineSnapshot clear = marked;
    clear.phase = "CLEAR";
    clear.why = "the raid is in, alive and rested; the dungeon brain clears";
    RaidTimelineSnapshot lucifron = clear;
    lucifron.bossesDone = 1;
    std::vector<RunTimelineEvent> const boss = RaidTimelineEvents(clear, lucifron);
    Check("a boss is one row", boss.size() == 1);
    if (boss.size() == 1)
    {
        CheckString("boss kind", boss[0].kind, "boss");
        CheckString("boss detail", boss[0].detail, "1 encounter done, 1 of 10 in all");
    }

    RaidTimelineSnapshot recover = lucifron;
    recover.phase = "RECOVER";
    recover.why = "the raid wiped; the dead are released and run back";
    recover.wipes = 1;
    recover.released = 40;
    std::vector<RunTimelineEvent> const wipe = RaidTimelineEvents(lucifron, recover);
    Check("a wipe is three rows", wipe.size() == 3);
    if (wipe.size() == 3)
    {
        CheckString("decisions first", wipe[0].kind, "wipe");
        CheckString("then the release", wipe[1].kind, "released");
        CheckString("released detail", wipe[1].detail,
                    "40 corpses released for the run back");
        CheckString("the phase last", wipe[2].kind, "phase");
        Check("stamped as the second attempt", wipe[2].runNumber == 2);
    }

    RaidTimelineSnapshot regrouped = clear;
    regrouped.phase = "HOLD";
    regrouped.regroups = 1;
    std::vector<RunTimelineEvent> const regroup = RaidTimelineEvents(clear, regrouped);
    Check("a regroup is a decision and a phase", regroup.size() == 2 &&
                                                     regroup[0].kind == "regroup" &&
                                                     regroup[1].kind == "phase");

    RaidTimelineSnapshot skipped = clear;
    skipped.skips = 1;
    std::vector<RunTimelineEvent> const skip = RaidTimelineEvents(clear, skipped);
    Check("a skip is one row", skip.size() == 1 && skip[0].kind == "dc_skip");

    RaidTimelineSnapshot done = clear;
    done.cleared = true;
    std::vector<RunTimelineEvent> const cleared = RaidTimelineEvents(clear, done);
    Check("cleared is one row", cleared.size() == 1 && cleared[0].kind == "cleared");

    std::vector<RunTimelineEvent> const released = RaidTimelineEvents(recover, idle);
    Check("an ended run writes its phase change and no decisions",
          released.size() == 1 && released[0].kind == "phase");
    if (released.size() == 1)
        CheckString("stamped with the run that ended", released[0].portal, "moltencore");
}

// #1207: the ASSEMBLE -> ENTER row says how many raiders the walk brought to
// the door, so 38 of 40 and 12 of 40 read apart in the run timeline.
void TheEnterRowSaysWhoReachedTheDoor()
{
    RaidTimelineSnapshot assemble;
    assemble.phase = "ASSEMBLE";
    assemble.why = "the head walks to the staging point";
    assemble.keyword = "moltencore";

    RaidTimelineSnapshot enter = assemble;
    enter.phase = "ENTER";
    enter.why = "the raid is at the door; members are knocked through";
    enter.atDoor = 38;
    enter.inRaid = 40;
    std::vector<RunTimelineEvent> const rows = RaidTimelineEvents(assemble, enter);
    Check("ASSEMBLE -> ENTER is one row", rows.size() == 1);
    if (rows.size() == 1)
    {
        CheckString("enter kind", rows[0].kind, "phase");
        CheckString("the row says who reached the door", rows[0].detail,
                    "ASSEMBLE -> ENTER: the raid is at the door; members are knocked "
                    "through; 38 of 40 raiders at the door");
    }

    RaidTimelineSnapshot quiet = enter;
    quiet.why.clear();
    quiet.atDoor = 12;
    std::vector<RunTimelineEvent> const bare = RaidTimelineEvents(assemble, quiet);
    if (bare.size() == 1)
        CheckString("without a why the count still reads", bare[0].detail,
                    "ASSEMBLE -> ENTER: 12 of 40 raiders at the door");
    else
        Check("a bare ASSEMBLE -> ENTER is one row", false);

    RaidTimelineSnapshot hold = enter;
    hold.phase = "HOLD";
    hold.why = "the head is inside; the raid gathers at the entrance";
    std::vector<RunTimelineEvent> const later = RaidTimelineEvents(enter, hold);
    if (later.size() == 1)
        CheckString("only the ENTER row carries the count", later[0].detail,
                    "ENTER -> HOLD: the head is inside; the raid gathers at the entrance");
    else
        Check("ENTER -> HOLD is one row", false);
}

}  // namespace

void TheTimelineNamesEachBossAndTheWipe()
{
    using namespace OverseerDecisions;
    typedef std::vector<uint8_t> Slots;
    Check("slot 0 is Lucifron", RaidBossName("moltencore", 0) == "Lucifron");
    Check("slot 5 is Baron Geddon", RaidBossName("moltencore", 5) == "Baron Geddon");
    Check("slot 8 is Majordomo", RaidBossName("moltencore", 8) == "Majordomo Executus");
    Check("slot 9 is Ragnaros", RaidBossName("moltencore", 9) == "Ragnaros");
    Check("slot 10 has no name", RaidBossName("moltencore", 10).empty());
    Check("another door has no names", RaidBossName("ubrs", 9).empty());

    Slots none(10, RAID_SLOT_IDLE);
    Slots lucifron = none;
    lucifron[0] = RAID_SLOT_DONE;
    Slots both = lucifron;
    both[8] = RAID_SLOT_DONE;
    both[9] = RAID_SLOT_DONE;
    Check("no change credits nothing", RaidBossesCredited("moltencore", none, none).empty());
    std::vector<std::string> const one = RaidBossesCredited("moltencore", none, lucifron);
    Check("one new DONE is one name", one.size() == 1 && one[0] == "Lucifron");
    std::vector<std::string> const two = RaidBossesCredited("moltencore", lucifron, both);
    Check("Majordomo and Ragnaros are named in script order",
          two.size() == 2 && two[0] == "Majordomo Executus" && two[1] == "Ragnaros");
    Check("a lost DONE is no credit", RaidBossesCredited("moltencore", both, none).empty());
    Check("an empty baseline credits nothing",
          RaidBossesCredited("moltencore", Slots(), both).empty());

    Slots geddon = lucifron;
    geddon[5] = RAID_SLOT_IN_PROGRESS;
    CheckString("in progress wins", std::to_string(RaidFightingSlot(-1, geddon)), "5");
    CheckString("a wiped boss back to idle is still remembered",
                std::to_string(RaidFightingSlot(5, lucifron)), "5");
    CheckString("a killed boss is forgotten", std::to_string(RaidFightingSlot(0, lucifron)),
                "-1");
    CheckString("wipe names the boss", RaidWipeOn("moltencore", 5), "wipe on Baron Geddon");
    CheckString("wipe with no fight is trash", RaidWipeOn("moltencore", -1), "wipe on trash");
    CheckString("a door with no names says nothing", RaidWipeOn("ubrs", 3), "");

    RaidTimelineSnapshot before;
    before.phase = "CLEAR";
    before.keyword = "moltencore";
    before.bossesTotal = 10;
    before.slots = none;
    RaidTimelineSnapshot after = before;
    after.bossesDone = 1;
    after.slots = lucifron;
    std::vector<RunTimelineEvent> const rows = RaidTimelineEvents(before, after);
    Check("the count row stays and the name row follows", rows.size() == 2);
    if (rows.size() == 2)
    {
        CheckString("count text kept", rows[0].detail, "1 encounter done, 1 of 10 in all");
        CheckString("boss kind", rows[1].kind, "boss");
        CheckString("name row", rows[1].detail, "Lucifron done");
    }

    RaidTimelineSnapshot wiped = after;
    wiped.wipes = 1;
    wiped.fighting = -1;
    after.fighting = 5;
    std::vector<RunTimelineEvent> const wipe = RaidTimelineEvents(after, wiped);
    Check("a wipe is one row", wipe.size() == 1);
    if (wipe.size() == 1)
        CheckString("wipe names the boss from before", wipe[0].detail,
                    "wipe on Baron Geddon: the raid wiped (wipe 1)");
    after.fighting = -1;
    std::vector<RunTimelineEvent> const trash = RaidTimelineEvents(after, wiped);
    if (trash.size() == 1)
        CheckString("a wipe with no fight is trash", trash[0].detail,
                    "wipe on trash: the raid wiped (wipe 1)");
    else
        Check("a trash wipe is one row", false);
}

int main()
{
    TheNamesAreThePhases();
    HoldSettlesThenClearsAndArmsOnlyThere();
    HoldWaitsForTheRaidButNotForEver();
    AShortRaidWaitsAtTheEntrance();
    AFightAtTheEntranceHoldsOnlyUntilTheCeiling();
    TheStallLadderRegroupsTwiceThenSkipsAndNeverEnds();
    AWipeIsTheBrainsNinetyPercent();
    AWipeIsRecoveredByRunningBack();
    AHeadOutsideWithTheRaidStandingWalksBack();
    AHeadDeadInsideIsLeftToTheHealers();
    AnEndedOrderStillReleasesFromInside();
    TheTimelineWritesEachStepOnce();
    TheEnterRowSaysWhoReachedTheDoor();
    TheTimelineNamesEachBossAndTheWipe();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("the raid clear decisions hold\n");
    return EXIT_SUCCESS;
}
