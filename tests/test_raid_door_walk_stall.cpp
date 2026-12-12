/*
 * The raid head's ASSEMBLE door-walk stall watch (wow-overseer issue #1788).
 *
 * A head whose door walk was sent once and then went silent: no instrument
 * explained the stall. These tests exercise the pure verdict and cause
 * classifiers that give ASSEMBLE its own stall watch, with boundaries at the
 * stall window and the move threshold, and the one-per-episode re-issue rule.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>

using OverseerDecisions::RaidDoorWalkStall;
using OverseerDecisions::RaidDoorWalkStallCause;
using OverseerDecisions::RaidDoorWalkStallCauseOf;
using OverseerDecisions::RaidDoorWalkStallFacts;
using OverseerDecisions::RaidDoorWalkStallVerdict;

namespace
{
int failures = 0;

void Check(bool ok, char const* what)
{
    if (!ok)
    {
        std::printf("FAIL %s\n", what);
        ++failures;
    }
}

// No walk was sent: nothing stalls, nothing is re-issued, whatever the clock.
void NoSentWalkNeverStalls()
{
    RaidDoorWalkStallFacts f;
    f.sent = false;
    f.stillSeconds = OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS + 1;
    f.reissued = false;
    Check(RaidDoorWalkStallVerdict(f, OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS) ==
              RaidDoorWalkStall::Walking,
          "no sent walk is never stalled");
}

// Exactly at the stall window, the window has fully elapsed: re-issue.
void SentWalkAtTheWindowIsReissued()
{
    RaidDoorWalkStallFacts f;
    f.sent = true;
    f.stillSeconds = OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS;
    f.reissued = false;
    Check(RaidDoorWalkStallVerdict(f, OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS) ==
              RaidDoorWalkStall::Reissue,
          "exactly at the window the window has elapsed, so re-issue");
}

// One second before the stall window, still watching.
void SentWalkOneSecondBeforeTheWindowIsStillWatching()
{
    RaidDoorWalkStallFacts f;
    f.sent = true;
    f.stillSeconds = OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS - 1;
    f.reissued = false;
    Check(RaidDoorWalkStallVerdict(f, OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS) ==
              RaidDoorWalkStall::Walking,
          "one second before the window still watches");
}

// Just past the stall window, the walk is re-issued once.
void SentWalkPastTheWindowIsReissuedOnce()
{
    RaidDoorWalkStallFacts f;
    f.sent = true;
    f.stillSeconds = OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS + 1;
    f.reissued = false;
    Check(RaidDoorWalkStallVerdict(f, OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS) ==
              RaidDoorWalkStall::Reissue,
          "a sent walk past the window is re-issued once");
}

// The re-issue is spent: a second stall in the same episode names a refusal.
void TheReissueIsSpentOnTheSecondStall()
{
    RaidDoorWalkStallFacts f;
    f.sent = true;
    f.stillSeconds = OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS + 1;
    f.reissued = true;
    Check(RaidDoorWalkStallVerdict(f, OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS) ==
              RaidDoorWalkStall::NameRefusal,
          "a second stall in the same episode names a refusal");
}

// After the re-issue was spent, a fresh window of stillness still watches:
// the second stall only names a refusal after a second full window.
void AReissuedHeadWithinTheFreshWindowIsStillWatching()
{
    RaidDoorWalkStallFacts f;
    f.sent = true;
    f.stillSeconds = 1;
    f.reissued = true;
    Check(RaidDoorWalkStallVerdict(f, OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS) ==
              RaidDoorWalkStall::Walking,
          "after re-issue, within the fresh window, still watches");
}

// A head that cannot act gets the CannotAct cause.
void AHeadThatCannotActIsCannotAct()
{
    Check(RaidDoorWalkStallCauseOf(false, 0) == RaidDoorWalkStallCause::CannotAct,
          "a head that cannot act is CannotAct");
    Check(RaidDoorWalkStallCauseOf(false, 5) == RaidDoorWalkStallCause::CannotAct,
          "a head that cannot act is CannotAct however many attempts upstream counted");
}

// A head that can act but was never tried gets NeverTried.
void AHeadThatCanActButWasNeverTriedIsNeverTried()
{
    Check(RaidDoorWalkStallCauseOf(true, 0) == RaidDoorWalkStallCause::NeverTried,
          "a head that can act but was never tried is NeverTried");
}

// A head that can act and upstream counted stuck gets TriedAndStuck.
void AHeadThatCanActAndIsStuckIsTriedAndStuck()
{
    Check(RaidDoorWalkStallCauseOf(true, 1) == RaidDoorWalkStallCause::TriedAndStuck,
          "a head that can act and upstream counted one attempt is TriedAndStuck");
    Check(RaidDoorWalkStallCauseOf(true, 5) == RaidDoorWalkStallCause::TriedAndStuck,
          "a head that can act and upstream counted many attempts is TriedAndStuck");
}
}  // namespace

int main()
{
    NoSentWalkNeverStalls();
    SentWalkOneSecondBeforeTheWindowIsStillWatching();
    SentWalkAtTheWindowIsReissued();
    SentWalkPastTheWindowIsReissuedOnce();
    TheReissueIsSpentOnTheSecondStall();
    AReissuedHeadWithinTheFreshWindowIsStillWatching();
    AHeadThatCannotActIsCannotAct();
    AHeadThatCanActButWasNeverTriedIsNeverTried();
    AHeadThatCanActAndIsStuckIsTriedAndStuck();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("raid door walk stall: all checks passed\n");
    return EXIT_SUCCESS;
}
