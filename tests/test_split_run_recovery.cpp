/*
 * A run that hearths its family out does not call the family back.
 *
 * THE READING THIS EXISTS FOR, measured on the dev realm 2026-11-01. Run
 * 1238102 stopped 394 yards from the Uldaman door and its walk out failed. Four
 * members hearthed to Stormwind. The fifth, bound in Ratchet, had its stone
 * withheld to keep the family on one continent, so it stayed inside alone. Ten
 * seconds later IDLE adopted the run at STAGED_INSIDE with 1 of 5 inside and
 * sent the four straight back to the door, and the run closed `split_failed`
 * with whoever arrived last still outside. Every `split_failed` the family took
 * after the bag fix came from this.
 *
 * Pinned here: the withheld stone is released once the family it was protecting
 * has gone, a run that is over is walked out rather than staged into and never
 * counts as done, and a living member outside does not hold the party past five
 * minutes.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <string>
#include <vector>

using OverseerDecisions::AdoptedExitProvesComplete;
using OverseerDecisions::DungeonCompletion;
using OverseerDecisions::DungeonRunCountsAsDone;
using OverseerDecisions::DungeonRunExitOutcome;
using OverseerDecisions::DungeonRunAdoptAt;
using OverseerDecisions::DungeonRunAdoptPhase;
using OverseerDecisions::DungeonRunEntryBlockers;
using OverseerDecisions::DungeonRunEntryState;
using OverseerDecisions::ExitFailureHearthStep;
using OverseerDecisions::FailedExitKeepsRunOver;
using OverseerDecisions::ExitHearthFacts;
using OverseerDecisions::ExitHearthStep;
using OverseerDecisions::OffContinentHearthLetThrough;
using OverseerDecisions::StagedInsideBackstopSeconds;
using OverseerDecisions::StagedInsideClockAfter;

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

constexpr time_t FULL_BACKSTOP = 15 * 60;

// The fifth member as run 1238102 left it: alive, standing, out of combat, stone
// ready, bound on map 1 behind a door that lets out on map 0, and the walk out
// failed for the first time a moment ago.
ExitHearthFacts WithheldStone()
{
    ExitHearthFacts facts;
    facts.inWorld = true;
    facts.onInsideMap = true;
    facts.alive = true;
    facts.carriesStone = true;
    facts.doorMapKnown = true;
    facts.doorMapId = 0;
    facts.bindMapId = 1;
    facts.failedWalkSeconds = 0;
    return facts;
}

void TheWithheldStoneStaysWithheldOnceTheFamilyHasGone()
{
    ExitHearthFacts facts = WithheldStone();
    Check("the family still inside keeps the stone withheld",
          ExitFailureHearthStep(facts) == ExitHearthStep::Impossible);

    // NOT EVEN ONCE THE FAMILY HAS GONE (#1388): its stones lead to the door's
    // continent, so this one, bound on the other, would split it again.
    facts.familyHearthedOut = true;
    Check("the family gone does not let a stone across the ocean",
          !OffContinentHearthLetThrough(facts));
    Check("so the last member is held for the walk out",
          ExitFailureHearthStep(facts) == ExitHearthStep::Impossible);

    ExitHearthFacts cooling = WithheldStone();
    cooling.familyHearthedOut = true;
    cooling.onCooldown = true;
    Check("a stone on cooldown is still no way out",
          ExitFailureHearthStep(cooling) == ExitHearthStep::Impossible);

    ExitHearthFacts homeside = WithheldStone();
    homeside.bindMapId = 0;
    homeside.familyHearthedOut = true;
    Check("a stone bound on the door's own map was never withheld",
          !OffContinentHearthLetThrough(homeside));
}

void ARunThatIsOverIsWalkedOutNotStagedInto()
{
    Check("one member left inside an unfinished, finished-with run walks out",
          DungeonRunAdoptAt(false, DungeonCompletion::NotYet, true) ==
              DungeonRunAdoptPhase::Exiting);
    Check("the whole party inside a finished-with run walks out",
          DungeonRunAdoptAt(true, DungeonCompletion::NotYet, true) ==
              DungeonRunAdoptPhase::Exiting);
    Check("a run nobody closed is still staged",
          DungeonRunAdoptAt(false, DungeonCompletion::NotYet) ==
              DungeonRunAdoptPhase::StagedInside);
    Check("and one with everybody inside is still cleared",
          DungeonRunAdoptAt(true, DungeonCompletion::NotYet) ==
              DungeonRunAdoptPhase::Clearing);
}

DungeonRunEntryState Inside()
{
    DungeonRunEntryState state;
    state.seen = true;
    state.alive = true;
    state.through = true;
    return state;
}

DungeonRunEntryState Outside(float yards)
{
    DungeonRunEntryState state;
    state.seen = true;
    state.alive = true;
    state.distanceFromDoor = yards;
    state.insideDoor = false;
    return state;
}

void ARunGivenUpOnDoesNotEndComplete()
{
    bool const givenUp = AdoptedExitProvesComplete(DungeonCompletion::NotYet);
    Check("an unfinished instance proves nothing", !givenUp);
    std::string const outcome = DungeonRunExitOutcome(givenUp, true, false);
    Check("so a run walked out because it is over ends stalled", outcome == "stalled");
    Check("and does not spend a run of the campaign", !DungeonRunCountsAsDone(outcome));

    Check("a mask the map cannot answer proves nothing either",
          !AdoptedExitProvesComplete(DungeonCompletion::Unknowable));
    Check("a cleared instance is still the proof it always was",
          AdoptedExitProvesComplete(DungeonCompletion::Complete));
}

void ALivingMemberOutsideEndsTheHoldInsideFiveMinutes()
{
    std::vector<DungeonRunEntryState> party(4, Inside());
    party.push_back(Outside(126.f));
    Check("a living member 126 yards out whose walk has failed gets 5 minutes",
          StagedInsideBackstopSeconds(party, FULL_BACKSTOP) == 5 * 60);

    party.back() = Outside(3712.f);
    Check("a walk of thirteen minutes can be working, so it keeps the backstop",
          StagedInsideBackstopSeconds(party, FULL_BACKSTOP) == FULL_BACKSTOP);

    party.back() = Outside(126.f);
    party.insert(party.begin(), Outside(3712.f));
    Check("one member on a long walk holds the door for the whole party",
          StagedInsideBackstopSeconds(party, FULL_BACKSTOP) == FULL_BACKSTOP);
    party.erase(party.begin());

    party.back() = Outside(9076.f);
    Check("a member 9076 yards out cannot arrive, so it gets 5 minutes",
          StagedInsideBackstopSeconds(party, FULL_BACKSTOP) == 5 * 60);

    party.back() = DungeonRunEntryState();
    party.back().seen = true;
    party.back().alive = true;
    Check("a member on another map cannot arrive either",
          StagedInsideBackstopSeconds(party, FULL_BACKSTOP) == 5 * 60);

    party.back() = Outside(300.f);
    party.back().alive = false;
    Check("a ghost's revival takes minutes of its own, so it keeps the backstop",
          StagedInsideBackstopSeconds(party, FULL_BACKSTOP) == FULL_BACKSTOP);

    party.back() = DungeonRunEntryState();
    Check("a member out of the world is not measured, so it keeps the backstop",
          StagedInsideBackstopSeconds(party, FULL_BACKSTOP) == FULL_BACKSTOP);

    party.back() = Inside();
    party.back().through = false;
    party.back().otherCopy = true;
    Check("a member in another copy is walked out by its own rule",
          StagedInsideBackstopSeconds(party, FULL_BACKSTOP) == FULL_BACKSTOP);
}

void AShorterPatienceStartsFromNow()
{
    Check("a ghost standing up at minute 6 gets 5 minutes of its own",
          StagedInsideClockAfter(100, 15 * 60, 5 * 60, 460) == 460);
    Check("the same patience keeps its clock",
          StagedInsideClockAfter(100, 5 * 60, 5 * 60, 460) == 100);
    Check("a longer patience keeps its clock",
          StagedInsideClockAfter(100, 5 * 60, 15 * 60, 460) == 100);
}

// THE RUN THAT STALLED AND WHOSE FIRST EXIT FAILED (#1778). Mask 491 of the 511 map
// 229 expects: the dungeon clear module said "All bosses cleared!", the mask
// said otherwise, and the run was booked as a stall that walks out. Its walk
// out failed with nobody able to hearth, the coordinator reset, and the run was
// adopted again at STAGED_INSIDE and ended 'left'.
void AStallSurvivesAFailedExitAndReAdoption()
{
    DungeonCompletion const completion = OverseerDecisions::DungeonRunCompletion(511u, 491u);
    Check("the mask is short of complete", completion == DungeonCompletion::NotYet);

    bool const kept = FailedExitKeepsRunOver(false, "dungeon clear stopped: All bosses cleared!");
    Check("a failed EXIT keeps the end of a run that stalled", kept);

    // Without the mark the run is adopted at STAGED_INSIDE and ends 'left'.
    Check("unmarked, the re-adopted run stages again",
          DungeonRunAdoptAt(false, completion, false) == DungeonRunAdoptPhase::StagedInside);
    Check("marked, it is adopted straight at EXIT",
          DungeonRunAdoptAt(false, completion, kept) == DungeonRunAdoptPhase::Exiting);
    bool const proves = AdoptedExitProvesComplete(completion, false);
    Check("and the short mask proves nothing", !proves);
    std::string const outcome = DungeonRunExitOutcome(proves, true, false);
    Check("so it ends stalled, not left", outcome == "stalled");
    Check("and does not spend a run of the campaign", !DungeonRunCountsAsDone(outcome));
}

void ACompleteRunKeepsItsProofAcrossAFailedExit()
{
    Check("a run that proved itself keeps its end", FailedExitKeepsRunOver(true, ""));
    Check("and still ends complete",
          std::string(DungeonRunExitOutcome(AdoptedExitProvesComplete(
                                                DungeonCompletion::Complete, true),
                                            false, false)) == "complete");
}

void APlainFailedExitIsNotMarkedOver()
{
    Check("a run that neither stalled nor proved itself is left as it was",
          !FailedExitKeepsRunOver(false, ""));
    Check("it is staged again as before",
          DungeonRunAdoptAt(false, DungeonCompletion::NotYet, false) ==
              DungeonRunAdoptPhase::StagedInside);
    Check("and ends left",
          std::string(DungeonRunExitOutcome(false, false, false)) == "left");
}

void ARunProvedBeforeItsExitStaysProved()
{
    Check("a map that cannot answer does not undo the clearing check's proof",
          AdoptedExitProvesComplete(DungeonCompletion::Unknowable, true));
    Check("an unproved given-up run proves nothing",
          !AdoptedExitProvesComplete(DungeonCompletion::Unknowable, false));
}

void TheReasonNamesWhyTheMemberIsNotComing()
{
    std::vector<DungeonRunEntryState> party(1, Outside(9076.f));
    party[0].name = "Member";
    std::string const far = DungeonRunEntryBlockers(party, 8.f);
    Check("a far member is named with its distance",
          far.find("9076y from the door") != std::string::npos);

    party[0].distanceFromDoor = 126.f;
    Check("a member outside the trigger is named with its distance (#1316)",
          DungeonRunEntryBlockers(party, 8.f) ==
              "Member (outside the trigger, 126y from the door)");
}

}  // namespace

int main()
{
    TheWithheldStoneStaysWithheldOnceTheFamilyHasGone();
    ARunThatIsOverIsWalkedOutNotStagedInto();
    ARunGivenUpOnDoesNotEndComplete();
    ALivingMemberOutsideEndsTheHoldInsideFiveMinutes();
    AShorterPatienceStartsFromNow();
    ARunProvedBeforeItsExitStaysProved();
    AStallSurvivesAFailedExitAndReAdoption();
    ACompleteRunKeepsItsProofAcrossAFailedExit();
    APlainFailedExitIsNotMarkedOver();
    TheReasonNamesWhyTheMemberIsNotComing();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("test_split_run_recovery: all passed\n");
    return 0;
}
