// The family CLEARING ladder and the guild finder run's ladder, fed the same
// readings, with every difference written down as an expected value and its
// reason (#1939, ADR 0007).
//
// The two runs have different lifecycles but supervise the dungeon module with
// the same rules, and the copies drift: the same defect was fixed on one side
// and later on the other (#1328 then #1331, #1514 then #1587) and the skip
// budget differs. The family's ladder is FamilyClearingNext and
// FamilyClearingEndNext; the guild's is GuildRunStallNext, GuildRunRearmNext
// and GuildRunArmAfterModuleStop. This test does not say which side is right.
// It says what each does with one reading, so the next person to merge or
// change either sees the gap before the realm does, and whoever decides which
// differences are deliberate starts from a list rather than a diff.
//
// A line that starts "SAME" is a reading both ladders answer alike. A line that
// starts "DIFF" is a difference, with the family's answer, the guild's answer and
// why. Changing a constant or a rung on either side changes a line here.
#include "overseer_decisions.h"

#include <cstdio>
#include <string>

using namespace OverseerDecisions;

namespace
{
int failures = 0;

void Check(char const* what, bool ok)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++failures;
}

constexpr time_t kNow = 100000;

char const* const kPartyWait =
    "Dungeon clear stopped: the party never became ready after 180s (Waiting on Uzza (low mana))";
char const* const kWipe = "Dungeon clear stopped: the party wiped. Type 'dc on' to resume.";
char const* const kCannon =
    "Dungeon event 'Iron Clad Door (Defias Cannon)' failed at step 1; ending dungeon clear.";
char const* const kCleared = "All bosses cleared!";

// One reading of a stuck run, in the terms both ladders can be asked in.
struct Reading
{
    unsigned secondsStill{0};         // since the leader last moved or a boss was credited
    unsigned secondsSinceCredit{0};   // since the last boss credit
    bool busy{false};                 // a member in combat (or the family's other busy states)
    bool brainStalled{false};         // the dungeon brain's own stall reason is set (guild only)
    unsigned skips{0};
    bool skipRefused{false};
    float yardsMoved{0.f};            // the leader's yards from its mark (family only)
    std::string stopReason;
};

RatchetLimits FamilyRatchet()
{
    // The adapter's DUNGEON_CLEAR_RATCHET: thirty yards from a mark, five minutes.
    return RatchetLimits{RatchetReading::DistanceFromLastMark, 30.f, FAMILY_CLEAR_STALL_SECONDS};
}

FamilyClearingFacts FamilyFacts(Reading const& r)
{
    FamilyClearingFacts facts;
    facts.stopReason = r.stopReason;
    facts.now = kNow;
    facts.marked = true;
    facts.progress = RatchetState{0.f, kNow - static_cast<time_t>(r.secondsStill), true};
    facts.ratchet = FamilyRatchet();
    facts.yardsFromMark = r.yardsMoved;
    facts.anyBusy = r.busy;
    facts.advancedAt = kNow - static_cast<time_t>(r.secondsStill);
    facts.skips = r.skips;
    facts.skipRefused = r.skipRefused;
    return facts;
}

FamilyClearingStep Family(Reading const& r)
{
    return FamilyClearingNext(FamilyFacts(r)).step;
}

GuildRunStallStep Guild(Reading const& r)
{
    GuildRunStallFacts facts;
    facts.armed = true;
    facts.fighting = r.busy;
    facts.brainStalled = r.brainStalled;
    facts.secondsStill = r.secondsStill;
    facts.secondsSinceCredit = r.secondsSinceCredit;
    facts.skips = r.skips;
    facts.skipRefused = r.skipRefused;
    return GuildRunStallNext(facts);
}

Reading Still(unsigned seconds, unsigned skips = 0)
{
    Reading r;
    r.secondsStill = seconds;
    r.secondsSinceCredit = seconds;
    r.brainStalled = true;
    r.skips = skips;
    return r;
}

void TheBudgetsAndWindows()
{
    // The numbers the rest of this file leans on.
    Check("the family skips 3 times before it ends", FAMILY_CLEAR_MAX_SKIPS == 3);
    Check("the guild skips 2 times before it ends", GUILD_RUN_MAX_SKIPS == 2);
    Check("the guild's stall window is the family's", GUILD_RUN_STALL_SECONDS == FAMILY_CLEAR_STALL_SECONDS);
    Check("the guild's busy ceiling is the family's", GUILD_RUN_STALL_BUSY_SECONDS == FAMILY_CLEAR_BUSY_CEILING_SECONDS);
    Check("the family re-arms a stopped module after 30 s", FAMILY_CLEAR_STOPPED_REARM_SECONDS == 30);
    Check("the guild asks the module again after 60 s", GUILD_RUN_REARM_SECONDS == 60);
    Check("the family spends 3 party-wait re-arms and so does the guild",
          FAMILY_CLEAR_WAIT_REARMS == 3 && GUILD_RUN_WAIT_REARMS == 3);
}

void ReadingsBothLaddersAnswerAlike()
{
    Check("SAME: a leader that has just moved is not stalled on either side",
          Family(Still(10)) == FamilyClearingStep::Nothing && Guild(Still(10)) == GuildRunStallStep::Nothing);
    Check("SAME: five minutes and a second still, the first skip is sent",
          Family(Still(301)) == FamilyClearingStep::Skip && Guild(Still(301)) == GuildRunStallStep::Skip);
    Check("SAME: the second skip is sent",
          Family(Still(301, 1)) == FamilyClearingStep::Skip && Guild(Still(301, 1)) == GuildRunStallStep::Skip);
    Check("SAME: a refused skip ends the ladder at once, whatever budget is left",
          [&]
          {
              Reading r = Still(301, 1);
              r.skipRefused = true;
              return Family(r) == FamilyClearingStep::Extract && Guild(r) == GuildRunStallStep::End;
          }());
    Check("SAME: a party busy past the ceiling stops being believed",
          [&]
          {
              Reading r = Still(901);
              r.busy = true;
              return Family(r) == FamilyClearingStep::Skip && Guild(r) == GuildRunStallStep::Skip;
          }());
    Check("SAME: a party that is busy and recently moved holds on both sides",
          [&]
          {
              Reading r = Still(400);
              r.busy = true;
              return Family(r) == FamilyClearingStep::Nothing && Guild(r) == GuildRunStallStep::Nothing;
          }());
}

void TheSkipBudget()
{
    // DIFF: 3 skips against 2. The family's third skip is the guild's end.
    Check("DIFF skip budget: with 2 skips sent the family sends a third", Family(Still(301, 2)) == FamilyClearingStep::Skip);
    Check("DIFF skip budget: with 2 skips sent the guild ends the run as Stalled", Guild(Still(301, 2)) == GuildRunStallStep::End);
    Check("with 3 skips sent the family ends too", Family(Still(301, 3)) == FamilyClearingStep::Extract);
}

void TheStallWindow()
{
    // DIFF: Ratchet stalls strictly past its patience, the guild at its window.
    Check("DIFF window edge: at exactly 300 s still the family waits (stalled is strictly past)",
          Family(Still(300)) == FamilyClearingStep::Nothing);
    Check("DIFF window edge: at exactly 300 s still the guild skips (a brain that says it is stalled, >=)",
          Guild(Still(300)) == GuildRunStallStep::Skip);

    // DIFF: the family does not ask the brain; the guild gives a silent brain 15 minutes.
    Reading quiet = Still(301);
    quiet.brainStalled = false;
    Check("DIFF quiet brain: at 301 s with a silent brain the family skips", Family(quiet) == FamilyClearingStep::Skip);
    Check("DIFF quiet brain: at 301 s with a silent brain the guild waits (it rests between pulls)",
          Guild(quiet) == GuildRunStallStep::Nothing);
    quiet.secondsStill = quiet.secondsSinceCredit = 900;
    Check("a silent brain is skipped by the guild at GUILD_RUN_QUIET_SECONDS", Guild(quiet) == GuildRunStallStep::Skip);

    // DIFF: the guild skips a stalled brain that keeps walking; the family's walking is progress.
    Reading pacing = Still(10);
    pacing.secondsSinceCredit = GUILD_RUN_CREDITLESS_SECONDS;
    pacing.yardsMoved = 60.f;
    Check("DIFF pacing: a stalled brain that walks, with no credit for 20 minutes, is skipped by the guild",
          Guild(pacing) == GuildRunStallStep::Skip);
    Check("DIFF pacing: the same walk is progress to the family, which re-marks and pays its skips back",
          Family(pacing) == FamilyClearingStep::Moved);
}

void TheBusyCeiling()
{
    // DIFF: the family keys the ceiling on the run's last progress and holds at exactly 900;
    // the guild keys it on the stillness clock and lets go at 900.
    Reading edge = Still(900);
    edge.busy = true;
    Check("DIFF busy edge: at exactly 900 s the family still believes a busy party (<=)", Family(edge) == FamilyClearingStep::Nothing);
    Check("DIFF busy edge: at exactly 900 s the guild no longer does (<)", Guild(edge) == GuildRunStallStep::Skip);
}

void MovementAndTheStop()
{
    Reading moved = Still(10);
    moved.yardsMoved = 60.f;
    Check("a family leader 60 yards from its mark has moved", Family(moved) == FamilyClearingStep::Moved);
    moved.stopReason = kWipe;
    Check("DIFF stopped yards: a stopped module's yards are not progress to the family",
          Family(moved) != FamilyClearingStep::Moved);
    Check("the first poll of a stretch is moved, not stalled",
          [&]
          {
              FamilyClearingFacts facts = FamilyFacts(Still(1000));
              facts.marked = false;
              return FamilyClearingNext(facts).step == FamilyClearingStep::Moved;
          }());
}

void TheSplit()
{
    // DIFF: only the guild reads a split group. The family has no such fact.
    GuildRunStallFacts split;
    split.armed = true;
    split.secondsSplit = GUILD_RUN_SPLIT_END_SECONDS;
    Check("DIFF split: the guild ends a group split for 20 minutes", GuildRunStallNext(split) == GuildRunStallStep::EndSplit);
    Check("DIFF split: the family, given the same still leader, does nothing about it", Family(Still(10)) == FamilyClearingStep::Nothing);
}

void TheLastBossRung()
{
    FamilyClearingFacts facts = FamilyFacts(Still(301));
    facts.skipWouldSpendLastBoss = true;
    Check("a skip that would spend the last Blackrock Depths boss spends the rung unsent",
          FamilyClearingNext(facts).step == FamilyClearingStep::SpendRung);
    facts.skips = 3;
    Check("with the budget gone that same run extracts", FamilyClearingNext(facts).step == FamilyClearingStep::Extract);
}

void ThePartyWaitStop()
{
    // The family re-arms with `dc on` after FAMILY_CLEAR_STOPPED_REARM_SECONDS of seeing the stop.
    FamilyClearingFacts facts = FamilyFacts(Still(10));
    facts.stopReason = kPartyWait;
    facts.stopSeenAt = kNow - 10;
    Check("DIFF party wait: the family waits out a 10 s old stop (grace 30 s)",
          FamilyClearingNext(facts).step == FamilyClearingStep::Grace);
    facts.stopSeenAt = kNow - FAMILY_CLEAR_STOPPED_REARM_SECONDS;
    Check("DIFF party wait: the family arms again once the stop is 30 s old",
          FamilyClearingNext(facts).step == FamilyClearingStep::Rearm);
    facts.rearms = FAMILY_CLEAR_WAIT_REARMS;
    Check("DIFF party wait: with its 3 re-arms spent the family falls back to its ladder (nothing at 10 s still)",
          FamilyClearingNext(facts).step == FamilyClearingStep::Nothing);
    facts.progress.since = kNow - 301;
    Check("DIFF party wait: ... and skips once the ladder's clock runs out",
          FamilyClearingNext(facts).step == FamilyClearingStep::Skip);

    // The guild re-arms at once, with an idempotent verb, paced by a 60 s cooldown.
    Check("DIFF party wait: the guild arms again at once while a re-arm is left",
          GuildRunArmAfterModuleStop(kPartyWait, 0, DungeonCompletion::NotYet) == GuildRunModuleStopStep::Rearm);
    Check("DIFF party wait: the guild ends the run at once with the 3 re-arms spent",
          GuildRunArmAfterModuleStop(kPartyWait, 3, DungeonCompletion::NotYet) == GuildRunModuleStopStep::EndWithReason);
    GuildRunRearmFacts rearm;
    rearm.armed = true;
    rearm.aliveInside = 4;
    rearm.secondsSinceIssued = 59;
    Check("DIFF party wait: the guild asks again no sooner than 60 s after the last ask",
          GuildRunRearmNext(rearm) == GuildRunRearmStep::Wait);
    rearm.secondsSinceIssued = 60;
    Check("DIFF party wait: ... and asks at 60 s", GuildRunRearmNext(rearm) == GuildRunRearmStep::Issue);
}

void OtherStops()
{
    // A stop the module says to resume from: the guild arms back into it; the family's ladder runs.
    Check("DIFF resumable stop: the guild arms again after a wipe",
          GuildRunArmAfterModuleStop(kWipe, 0, DungeonCompletion::NotYet) == GuildRunModuleStopStep::Rearm);
    FamilyClearingFacts wipe = FamilyFacts(Still(10));
    wipe.stopReason = kWipe;
    Check("DIFF resumable stop: the family does not re-arm a wipe, its ladder waits for its clock",
          FamilyClearingNext(wipe).step == FamilyClearingStep::Nothing);
    wipe.progress.since = kNow - 301;
    Check("DIFF resumable stop: ... and skips, to a module that is off, once it runs out",
          FamilyClearingNext(wipe).step == FamilyClearingStep::Skip);

    // A stop the module ended on: the guild ends the run at once with the module's reason.
    Check("DIFF failed event: the guild ends the run at once with the module's reason",
          GuildRunArmAfterModuleStop(kCannon, 0, DungeonCompletion::NotYet) == GuildRunModuleStopStep::EndWithReason);
    FamilyClearingFacts cannon = FamilyFacts(Still(10));
    cannon.stopReason = kCannon;
    Check("DIFF failed event: the family's ladder is still running, nothing yet at 10 s still",
          FamilyClearingNext(cannon).step == FamilyClearingStep::Nothing);
    cannon.progress.since = kNow - 301;
    cannon.skipRefused = true;
    Check("DIFF failed event: a refused skip ends the family's run (the ladder is the only end)",
          FamilyClearingNext(cannon).step == FamilyClearingStep::Extract);

    Check("a clear module is armed again by the guild", GuildRunArmAfterModuleStop("", 0, DungeonCompletion::NotYet) == GuildRunModuleStopStep::Rearm);
}

void TheClearedStop()
{
    // DIFF: when the module finishes. The guild books it at once, the family only after a refused skip.
    Check("DIFF cleared: the guild ends complete at once when the mask agrees",
          GuildRunArmAfterModuleStop(kCleared, 0, DungeonCompletion::Complete) == GuildRunModuleStopStep::EndComplete);
    Check("DIFF cleared: the family books it stalled until a skip is refused",
          FamilyClearingEndNext(kCleared, false, DungeonCompletion::Complete) == FamilyClearingEnd::Stalled);
    Check("DIFF cleared: ... and complete once one is",
          FamilyClearingEndNext(kCleared, true, DungeonCompletion::Complete) == FamilyClearingEnd::Complete);

    // SAME: a mask that says a boss is left outranks the module's count (#1514, #1587).
    Check("SAME: a mask that says NotYet outranks the module, on the guild side",
          GuildRunArmAfterModuleStop(kCleared, 0, DungeonCompletion::NotYet) == GuildRunModuleStopStep::EndWithReason);
    Check("SAME: ... and on the family side, even after a refused skip",
          FamilyClearingEndNext(kCleared, true, DungeonCompletion::NotYet) == FamilyClearingEnd::Stalled);
    // SAME: a map that credits nothing has no mask to contradict it.
    Check("SAME: an unknowable mask lets the module's count stand, guild side",
          GuildRunArmAfterModuleStop(kCleared, 0, DungeonCompletion::Unknowable) == GuildRunModuleStopStep::EndComplete);
    Check("SAME: ... and family side",
          FamilyClearingEndNext(kCleared, true, DungeonCompletion::Unknowable) == FamilyClearingEnd::Complete);
    Check("every other stop is booked stalled by the family, refused or not",
          FamilyClearingEndNext(kCannon, true, DungeonCompletion::Complete) == FamilyClearingEnd::Stalled);
}

void TheVerdictComposesTheHelpers()
{
    // The verdict is the adapter's old calls in one place: pin it to them over a sweep of readings.
    int differing = 0;
    unsigned const stills[] = {0, 299, 300, 301, 899, 900, 901, 2000};
    for (unsigned still : stills)
        for (unsigned skips = 0; skips <= 4; ++skips)
            for (int busy = 0; busy <= 1; ++busy)
                for (int refused = 0; refused <= 1; ++refused)
                {
                    Reading r = Still(still, skips);
                    r.busy = busy != 0;
                    r.skipRefused = refused != 0;
                    FamilyClearingFacts facts = FamilyFacts(r);
                    RatchetState state = facts.progress;
                    RatchetVerdict const progress = Ratchet(state, 0.f, kNow, facts.ratchet);
                    bool const holds = DungeonClearBusyStillHolds(r.busy, facts.advancedAt, kNow,
                                                                  FAMILY_CLEAR_BUSY_CEILING_SECONDS);
                    DungeonClearStallAction const action = DungeonClearStallDecision(
                        false, holds, false, progress.stalled, skips, FAMILY_CLEAR_MAX_SKIPS, r.skipRefused);
                    FamilyClearingVerdict const verdict = FamilyClearingNext(facts);
                    FamilyClearingStep const want =
                        action == DungeonClearStallAction::Nothing ? FamilyClearingStep::Nothing
                        : action == DungeonClearStallAction::Skip  ? FamilyClearingStep::Skip
                                                                   : FamilyClearingStep::Extract;
                    if (verdict.step != want || verdict.busyHolds != holds)
                    {
                        std::printf("FAIL  verdict differs from the helpers at still=%u skips=%u busy=%d refused=%d\n",
                                    still, skips, busy, refused);
                        ++failures;
                        ++differing;
                    }
                }
    Check("the verdict matches DungeonClearStallDecision over the swept readings", differing == 0);
}
}  // namespace

int main()
{
    TheBudgetsAndWindows();
    ReadingsBothLaddersAnswerAlike();
    TheSkipBudget();
    TheStallWindow();
    TheBusyCeiling();
    MovementAndTheStop();
    TheSplit();
    TheLastBossRung();
    ThePartyWaitStop();
    OtherStops();
    TheClearedStop();
    TheVerdictComposesTheHelpers();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("all ok\n");
    return 0;
}
