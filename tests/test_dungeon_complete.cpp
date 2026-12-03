/*
 * Whether an encounter or quest goal finishes a dungeon run, and what word
 * that puts on its row (#226, #972).
 *
 * This compiles against the pure decision file and nothing from AzerothCore.
 * The world adapter builds the expected mask out of the same DungeonEncounter
 * list the core credits kills against, and reads the completed mask off the
 * instance save; this test pins what those two numbers mean, and in particular
 * that a map which credits nothing is never read as finished.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <string>

using OverseerDecisions::DungeonCompletion;
using OverseerDecisions::DungeonRunCompletion;
using OverseerDecisions::DungeonRunExpectedMask;
using OverseerDecisions::DungeonRunFactionExpectedMask;
using OverseerDecisions::DungeonMapHasIndependentWings;
using OverseerDecisions::DungeonRunExitOutcome;
using OverseerDecisions::DungeonQuestObjective;
using OverseerDecisions::DungeonQuestGoalReady;

namespace
{

int failures = 0;

char const* Name(DungeonCompletion c)
{
    switch (c)
    {
        case DungeonCompletion::Unknowable: return "Unknowable";
        case DungeonCompletion::NotYet:     return "NotYet";
        case DungeonCompletion::Complete:   return "Complete";
    }
    return "?";
}

void Check(char const* what, DungeonCompletion got, DungeonCompletion want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, want %s\n", what, Name(got), Name(want));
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

void CheckWord(char const* what, char const* got, char const* want)
{
    if (std::string(got) == want)
        return;
    std::printf("FAIL %s: got %s, want %s\n", what, got, want);
    ++failures;
}

void ModuleAllClearedNeedsTheMaskToAgree()
{
    using OverseerDecisions::DungeonModuleStopProvesComplete;
    std::string const cleared = "Dungeon clear stopped: All bosses cleared!";
    // #1514: run 1903593, mask 495 of the map's wider list, the Emperor alive.
    CheckBool("module says cleared, mask says not yet",
              DungeonModuleStopProvesComplete(cleared, DungeonCompletion::NotYet), false);
    CheckBool("module says cleared, mask agrees",
              DungeonModuleStopProvesComplete(cleared, DungeonCompletion::Complete), true);
    CheckBool("module says cleared, map credits nothing",
              DungeonModuleStopProvesComplete(cleared, DungeonCompletion::Unknowable), true);
    CheckBool("another stop never proves it",
              DungeonModuleStopProvesComplete("Dungeon clear stopped: wiped",
                                              DungeonCompletion::Complete), false);
}

void AClearCountedOnAnotherMemberStillProvesIt()
{
    // #1483: the module logs its stop on its own elected leader, which need
    // not be the run's leader. The watchdog reads the party's stop texts with
    // the leader first, so the leader's empty text must not hide the clear.
    using OverseerDecisions::DungeonModuleStopProvesComplete;
    using OverseerDecisions::FirstDungeonStopReason;
    std::string const cleared = "Dungeon clear stopped: All bosses cleared!";
    CheckBool("a clear held by a member other than the leader proves it",
              DungeonModuleStopProvesComplete(FirstDungeonStopReason({"", cleared, ""}),
                                              DungeonCompletion::Unknowable),
              true);
    CheckBool("the leader's empty text alone proves nothing",
              DungeonModuleStopProvesComplete(FirstDungeonStopReason({""}),
                                              DungeonCompletion::Unknowable),
              false);
    CheckBool("a clear on another member still needs the mask to agree",
              DungeonModuleStopProvesComplete(FirstDungeonStopReason({"", cleared}),
                                              DungeonCompletion::NotYet),
              false);
}

void AMapThatCreditsNothingIsNeverFinished()
{
    // THE TRAP THIS ENUM EXISTS FOR. Zero bits are all set, so a bool-returning
    // version of this would report a finished dungeon the instant the party
    // walked in, which is exactly why the boss-state route was rejected.
    Check("no expectation, nothing done", DungeonRunCompletion(0, 0),
          DungeonCompletion::Unknowable);
    Check("no expectation, bits set anyway", DungeonRunCompletion(0, 255),
          DungeonCompletion::Unknowable);
}

void EveryCreditedEncounterMeansComplete()
{
    // The measured Wailing Caverns clear: eight encounters, indices 0 to 7, all
    // credited, on a script that never calls SetBossState.
    Check("wailing caverns, all eight", DungeonRunCompletion(255, 255),
          DungeonCompletion::Complete);
    Check("a single encounter", DungeonRunCompletion(1, 1),
          DungeonCompletion::Complete);
    // Non-contiguous indices are ordinary: the bit is `1 << encounterIndex` and
    // nothing promises those are packed from zero.
    Check("sparse indices", DungeonRunCompletion(0b10010001, 0b10010001),
          DungeonCompletion::Complete);
}

void OneEncounterShortIsNotFinished()
{
    Check("seven of eight", DungeonRunCompletion(255, 127), DungeonCompletion::NotYet);
    Check("nothing done yet", DungeonRunCompletion(255, 0), DungeonCompletion::NotYet);
    // The last boss alone missing is the case that matters most: it is what a
    // party looks like when it has cleared everything on the way in.
    Check("only the last one left", DungeonRunCompletion(255, 0b01111111),
          DungeonCompletion::NotYet);
    Check("only the first done", DungeonRunCompletion(0b10010001, 0b00000001),
          DungeonCompletion::NotYet);
}

void BitsTheMapDoesNotCreditAreIgnored()
{
    // The save is written by the core and outlives this module's opinions. A
    // bit from a difficulty this run is not on says nothing about this run, and
    // must not be able to make a run look unfinished OR finished on its own.
    Check("extra bits, expectation met", DungeonRunCompletion(0b0011, 0b1111),
          DungeonCompletion::Complete);
    Check("extra bits, expectation not met", DungeonRunCompletion(0b0011, 0b1101),
          DungeonCompletion::NotYet);
}

void IndependentWingsUseOnlyTheirVerifiedEncounters()
{
    constexpr uint32_t mapMask = 0b1111111;
    constexpr uint32_t graveyardMask = 0b0000011;
    CheckBool("Scarlet Graveyard selects its two encounter bits",
             DungeonRunExpectedMask(189, mapMask, graveyardMask) == graveyardMask, true);
    Check("Scarlet Graveyard is complete after its two bosses",
          DungeonRunCompletion(DungeonRunExpectedMask(189, mapMask, graveyardMask),
                               graveyardMask), DungeonCompletion::Complete);
    Check("Scarlet Graveyard remains incomplete after one boss",
          DungeonRunCompletion(DungeonRunExpectedMask(189, mapMask, graveyardMask),
                               0b0000001), DungeonCompletion::NotYet);
    CheckBool("an unconfigured independent wing fails closed",
             DungeonRunExpectedMask(189, mapMask, 0) == 0, true);
    CheckBool("connected maps keep their full encounter mask",
             DungeonRunExpectedMask(389, 0b1111, 0b0001) == 0b1111, true);
}

void AnEventGatedBossIsNotRequired()
{
    // wow-dev 2026-10-03: a full Gnomeregan clear credited mask 58 of 62. The
    // missing bit is Grubbis, who spawns only with the Emi Shortfuse escort.
    constexpr uint32_t gnomeregan = 0b111110;
    Check("Gnomeregan is complete without Grubbis",
          DungeonRunCompletion(DungeonRunExpectedMask(90, gnomeregan, 0), 58),
          DungeonCompletion::Complete);
    Check("Gnomeregan still waits on Thermaplugg",
          DungeonRunCompletion(DungeonRunExpectedMask(90, gnomeregan, 0), 58 & ~(1u << 5)),
          DungeonCompletion::NotYet);
    CheckBool("Wailing Caverns does not require Mutanus",
             DungeonRunExpectedMask(43, 0xFF, 0) == 0x7F, true);
    CheckBool("Razorfen Downs does not require Tuten'kash",
             DungeonRunExpectedMask(129, 0b1111, 0) == 0b1110, true);
    CheckBool("Zul'Farrak does not require Gahz'rilla",
             DungeonRunExpectedMask(209, 0xFF, 0) == 0xFD, true);
    CheckBool("a map with no gated boss is unchanged",
             DungeonRunExpectedMask(389, 0b1111, 0) == 0b1111, true);
}

void FriendlyFactionEncountersAreNotRequired()
{
    constexpr uint32_t uldamanMapMask = 0b11110111;
    constexpr uint32_t allianceCredits = 0b11110101;
    uint32_t const allianceExpected = DungeonRunFactionExpectedMask(
        70, DungeonRunExpectedMask(70, uldamanMapMask, 0), true);
    uint32_t const hordeExpected = DungeonRunFactionExpectedMask(
        70, DungeonRunExpectedMask(70, uldamanMapMask, 0), false);

    CheckBool("Alliance does not wait for friendly Lost Dwarves kill credit",
              allianceExpected == allianceCredits, true);
    Check("Alliance Uldaman completes after every creditable encounter",
          DungeonRunCompletion(allianceExpected, allianceCredits),
          DungeonCompletion::Complete);
    Check("Horde Uldaman still requires Lost Dwarves",
          DungeonRunCompletion(hordeExpected, allianceCredits),
          DungeonCompletion::NotYet);
    CheckBool("other maps keep the same faction mask",
              DungeonRunFactionExpectedMask(389, 0b1111, true) == 0b1111, true);
}

void TheUpperSpireIsNotPartOfALowerSpireRun()
{
    // #580. DungeonEncounter.dbc, map 229, normal difficulty (dev realm client
    // data, 2026-10-18): 14 encounters, bits 0 to 13. Bits 0 to 8 are the
    // Lower Spire, Highlord Omokk to Overlord Wyrmthalak; bits 9 to 13 the
    // Upper Spire, Pyroguard Emberseer to General Drakkisath. Both share
    // areatriggers 1468 and 1470, and the Dragonspine Door between them
    // (gameobject 164725) spawns open with lock 0, so nothing at the door
    // stops a Lower Spire party walking on. The client lists the Upper Spire
    // as a raid (LFGDungeons 44, type 2), and no portal row runs it.
    constexpr uint32_t spire = (1u << 14) - 1;
    constexpr uint32_t lower = (1u << 9) - 1;
    constexpr uint32_t wyrmthalak = 1u << 8;
    constexpr uint32_t urok = 1u << 4;
    constexpr uint32_t voone = 1u << 2;
    CheckBool("a Lower Spire run expects the Lower Spire's bosses but Urok",
             DungeonRunExpectedMask(229, spire, 0) == (lower & ~urok), true);
    // #1792: two Lower Spire runs ended at mask 491, every bit
    // but Voone (2) and Urok (4). Urok is summoned at his tribute pile and
    // nothing drives that, so his bit is not required; Voone is a standing
    // boss and still is.
    Check("a Lower Spire run is complete without Urok",
          DungeonRunCompletion(DungeonRunExpectedMask(229, spire, 0), lower & ~urok),
          DungeonCompletion::Complete);
    Check("but not without War Master Voone (mask 491)",
          DungeonRunCompletion(DungeonRunExpectedMask(229, spire, 0), 491u),
          DungeonCompletion::NotYet);
    CheckBool("491 is every Lower Spire bit but Voone and Urok",
             491u == (lower & ~urok & ~voone), true);
    Check("a Lower Spire run is complete at Overlord Wyrmthalak",
          DungeonRunCompletion(DungeonRunExpectedMask(229, spire, 0), lower),
          DungeonCompletion::Complete);
    Check("and not before him",
          DungeonRunCompletion(DungeonRunExpectedMask(229, spire, 0), lower & ~wyrmthalak),
          DungeonCompletion::NotYet);
    CheckBool("Blackrock Spire is not a split-wing map",
             DungeonMapHasIndependentWings(229), false);
    CheckBool("Blackrock Depths, next door, keeps its whole mask",
             DungeonRunExpectedMask(230, (1u << 19) - 1, 0) == (1u << 19) - 1, true);
}

void TheOutcomeWordPrefersProofOverInference()
{
    CheckWord("plain walk out", DungeonRunExitOutcome(false, false, false), "left");
    CheckWord("watchdog gave up", DungeonRunExitOutcome(false, true, false), "stalled");
    CheckWord("proved finished", DungeonRunExitOutcome(true, false, false), "complete");
    // Both at once is real: the watchdog can spend its skips on the last pull
    // of a dungeon that then finishes. The mask is a fact, the stall is an
    // inference from not having moved, so the fact wins.
    CheckWord("finished after a stall", DungeonRunExitOutcome(true, true, false), "complete");
    // The third input is #429's, and it does not disturb either of the two
    // above: the bag exit only ever names a run nothing else had a word for.
    // Its own cases live in tests/test_dungeon_bags.cpp.
    CheckWord("bags ended it", DungeonRunExitOutcome(false, false, true), "evacuated");
}

void TheNewWordStillCountsAsARun()
{
    // 'complete' must be on the entered side of the campaign counter, or a
    // finished run would stop filling the slot it just earned. This is the
    // property #225's deny-list gives by default, pinned here so that a later
    // edit to that list has to break this test to break the campaign.
    if (!OverseerDecisions::DungeonRunEnteredTheInstance("complete"))
    {
        std::printf("FAIL complete does not count as a run that happened\n");
        ++failures;
    }
    if (OverseerDecisions::DungeonRunTrailingFailures({"complete", "staging_failed"}) != 0u)
    {
        std::printf("FAIL a complete run does not break the failure streak\n");
        ++failures;
    }
}

void EveryHolderMustFinishOnlyObjectivesOnThisMap()
{
    std::vector<DungeonQuestObjective> goals = {
        {100, "tank", true, true}, {100, "healer", true, false},
        {100, "healer", false, false}, {200, "tank", false, false}};
    CheckBool("one holder is still short", DungeonQuestGoalReady(goals), false);
    goals[1].complete = true;
    CheckBool("other-map objectives do not block", DungeonQuestGoalReady(goals), true);
    goals.erase(goals.begin(), goals.begin() + 3);
    CheckBool("a quest with no objective on this map is not a goal",
              DungeonQuestGoalReady(goals), false);
    goals.clear();
    CheckBool("an empty quest log cannot finish a run", DungeonQuestGoalReady(goals), false);
}

void TurnInWaitsForTheWholeParty()
{
    CheckBool("all five within thirty yards",
              OverseerDecisions::DungeonQuestTurnInReady({12, 16, 22, 29, 30}, 5), true);
    CheckBool("one member too far",
              OverseerDecisions::DungeonQuestTurnInReady({12, 16, 22, 29, 31}, 5), false);
    CheckBool("one member absent",
              OverseerDecisions::DungeonQuestTurnInReady({12, 16, 22, 29}, 5), false);
}

} // namespace

int main()
{
    CheckBool("Scarlet Monastery is a split-wing map",
          DungeonMapHasIndependentWings(189), true);
    CheckBool("Deadmines is not a split-wing map",
          DungeonMapHasIndependentWings(36), false);
    // #431: Dire Maul's three wings share map 429 and do not connect inside.
    CheckBool("Dire Maul is a split-wing map",
          DungeonMapHasIndependentWings(429), true);
    // Maraudon's two doors share map 349 and one connected interior, so a run
    // from either door can clear every encounter the map credits.
    CheckBool("Maraudon is not a split-wing map",
          DungeonMapHasIndependentWings(349), false);
    ModuleAllClearedNeedsTheMaskToAgree();
    AClearCountedOnAnotherMemberStillProvesIt();
    AMapThatCreditsNothingIsNeverFinished();
    EveryCreditedEncounterMeansComplete();
    OneEncounterShortIsNotFinished();
    BitsTheMapDoesNotCreditAreIgnored();
    IndependentWingsUseOnlyTheirVerifiedEncounters();
    AnEventGatedBossIsNotRequired();
    FriendlyFactionEncountersAreNotRequired();
    TheUpperSpireIsNotPartOfALowerSpireRun();
    TheOutcomeWordPrefersProofOverInference();
    TheNewWordStillCountsAsARun();
    EveryHolderMustFinishOnlyObjectivesOnThisMap();
    TurnInWaitsForTheWholeParty();
    if (!failures)
        std::printf("a finished dungeon is provable, and an unknowable one is not finished\n");
    return failures ? 1 : 0;
}
