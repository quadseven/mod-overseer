/*
 * A combat flag that never clears is released, and a real fight never is
 * (#1390).
 *
 * The live failure: a quester refused `character is in combat` on every walk,
 * crossing and vendor errand for more than 29 hours, at one position, with no
 * fight, death or kill line between the refusals. The rule in
 * src/overseer_stale_combat.h releases a character that has been in combat
 * with no hostile in reach for ten unbroken minutes in the open world.
 *
 * THE NEGATIVE TESTS MATTER MOST: a live attacker, a stretch under the bound,
 * a hostile that comes back mid-stretch, and an instanced map must all keep
 * the character in combat. A rule that dropped any of those would cut real
 * fights short.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_stale_combat.h"

#include <cstdio>
#include <cstdlib>

using OverseerDecisions::DecideStaleCombat;
using OverseerDecisions::ForgetStaleCombat;
using OverseerDecisions::PetFightFacts;
using OverseerDecisions::ReleaseEndsPetFight;
using OverseerDecisions::ReleaseLetsGoOfTarget;
using OverseerDecisions::ReleaseSendsHome;
using OverseerDecisions::SayStaleCombatHeld;
using OverseerDecisions::STALE_COMBAT_BLINK_SECONDS;
using OverseerDecisions::STALE_COMBAT_REACH_YARDS;
using OverseerDecisions::STALE_COMBAT_RELEASE_SECONDS;
using OverseerDecisions::STALE_COMBAT_SAY_HELD_SECONDS;
using OverseerDecisions::STALE_COMBAT_STANDOFF_MOVE_YARDS;
using OverseerDecisions::STALE_COMBAT_STANDOFF_SECONDS;
using OverseerDecisions::StaleCombatFacts;
using OverseerDecisions::StaleCombatStep;
using OverseerDecisions::StaleCombatVerdict;

namespace
{

int failures = 0;

char const* Name(StaleCombatVerdict v)
{
    switch (v)
    {
        case StaleCombatVerdict::NotInCombat:   return "not in combat";
        case StaleCombatVerdict::OutOfScope:    return "out of scope";
        case StaleCombatVerdict::HeldByHostile: return "held by hostile";
        case StaleCombatVerdict::Watching:      return "watching";
        case StaleCombatVerdict::Release:       return "release";
        case StaleCombatVerdict::StandoffWatching: return "standoff watching";
        case StaleCombatVerdict::ReleaseStandoff:  return "release standoff";
    }
    return "unknown";
}

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

void CheckVerdict(char const* what, StaleCombatVerdict got, StaleCombatVerdict want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, wanted %s\n", what, Name(got), Name(want));
    ++failures;
}

constexpr time_t T0 = 1794000000;

StaleCombatFacts Stale(time_t now)
{
    StaleCombatFacts f;
    f.alive = true;
    f.inCombat = true;
    f.onInstanceMap = false;
    f.hostilesInReach = 0;
    f.now = now;
    return f;
}

void TheBoundsAreTheLiveOnes()
{
    Check("release bound is ten minutes", STALE_COMBAT_RELEASE_SECONDS == 600);
    Check("reach is forty yards", STALE_COMBAT_REACH_YARDS == 40.0f);
    Check("held line every thirty minutes", STALE_COMBAT_SAY_HELD_SECONDS == 1800);
}

// The measured case, replayed on the engagement poll's 8 second clock: empty
// combat from T0, released on the first poll at or past ten minutes.
void EmptyCombatPastTheBoundIsReleased()
{
    time_t since = 0;
    StaleCombatStep step;
    time_t t = T0;
    for (; t < T0 + STALE_COMBAT_RELEASE_SECONDS; t += 8)
    {
        step = DecideStaleCombat(Stale(t), since, 0);
        CheckVerdict("empty combat under the bound is watched", step.verdict,
                     StaleCombatVerdict::Watching);
        since = step.emptySince;
    }
    Check("the stretch began at the first poll", since == T0);
    step = DecideStaleCombat(Stale(t), since, 0);
    CheckVerdict("empty combat at the bound is released", step.verdict,
                 StaleCombatVerdict::Release);
    Check("the release says how long it was held", step.heldSeconds == t - T0);
    Check("the release forgets the stretch", step.emptySince == 0);
}

void UnderTheBoundIsNotReleased()
{
    StaleCombatStep const step =
        DecideStaleCombat(Stale(T0 + STALE_COMBAT_RELEASE_SECONDS - 1), T0, 0);
    CheckVerdict("one second under the bound is watched", step.verdict,
                 StaleCombatVerdict::Watching);
    Check("and the stretch is carried", step.emptySince == T0);
}

void ALiveAttackerIsNeverReleased()
{
    StaleCombatFacts f = Stale(T0 + 29 * 3600);
    f.hostilesInReach = 1;
    StaleCombatStep const step = DecideStaleCombat(f, T0, 0);
    CheckVerdict("a hostile in reach holds, however long", step.verdict,
                 StaleCombatVerdict::HeldByHostile);
    Check("and restarts the stretch", step.emptySince == 0);
}

// A hostile that comes back mid-stretch restarts the clock: only an unbroken
// stretch counts, so a fight with a gap in it is never released at its end.
void AHostileMidStretchRestartsTheClock()
{
    time_t since = DecideStaleCombat(Stale(T0), 0, 0).emptySince;
    StaleCombatFacts back = Stale(T0 + 300);
    back.hostilesInReach = 2;
    since = DecideStaleCombat(back, since, 0).emptySince;
    Check("a hostile ends the stretch", since == 0);
    since = DecideStaleCombat(Stale(T0 + 308), since, 0).emptySince;
    Check("the next empty poll starts a new one", since == T0 + 308);
    StaleCombatStep const step = DecideStaleCombat(Stale(T0 + 600), since, 0);
    CheckVerdict("ten minutes after the first poll is not ten unbroken minutes",
                 step.verdict, StaleCombatVerdict::Watching);
}

void OutOfCombatOrDeadForgets()
{
    StaleCombatFacts f = Stale(T0 + 900);
    f.inCombat = false;
    StaleCombatStep step = DecideStaleCombat(f, T0, 0);
    CheckVerdict("out of combat", step.verdict, StaleCombatVerdict::NotInCombat);
    Check("out of combat forgets the stretch", step.emptySince == 0);
    f = Stale(T0 + 900);
    f.alive = false;
    step = DecideStaleCombat(f, T0, 0);
    CheckVerdict("dead", step.verdict, StaleCombatVerdict::NotInCombat);
}

void AnInstancedMapIsNotJudged()
{
    StaleCombatFacts f = Stale(T0 + 3600);
    f.onInstanceMap = true;
    StaleCombatStep const step = DecideStaleCombat(f, T0, 0);
    CheckVerdict("dungeon, raid, battleground or arena", step.verdict,
                 StaleCombatVerdict::OutOfScope);
    Check("and nothing is carried", step.emptySince == 0);
}

void AClockFromTheFutureRestarts()
{
    StaleCombatStep const step = DecideStaleCombat(Stale(T0), T0 + 5000, 0);
    CheckVerdict("a stretch that began after now restarts", step.verdict,
                 StaleCombatVerdict::Watching);
    Check("from now", step.emptySince == T0);
}

void TheHeldLineIsBounded()
{
    Check("not under thirty minutes",
          !SayStaleCombatHeld(T0 + STALE_COMBAT_SAY_HELD_SECONDS - 1, T0, 0));
    Check("at thirty minutes, never said",
          SayStaleCombatHeld(T0 + STALE_COMBAT_SAY_HELD_SECONDS, T0, 0));
    Check("not again a minute later",
          !SayStaleCombatHeld(T0 + STALE_COMBAT_SAY_HELD_SECONDS + 60, T0,
                              T0 + STALE_COMBAT_SAY_HELD_SECONDS));
    Check("again thirty minutes later",
          SayStaleCombatHeld(T0 + 2 * STALE_COMBAT_SAY_HELD_SECONDS, T0,
                             T0 + STALE_COMBAT_SAY_HELD_SECONDS));
    Check("never without a combat start", !SayStaleCombatHeld(T0 + 99999, 0, 0));
}

// #1411, the measured case: a character at full health, a creature five yards
// off at full health, the character unmoved, for hours. On the 8 second poll
// it is watched for fifteen minutes and then released as a standoff.
StaleCombatFacts Standoff(time_t now)
{
    StaleCombatFacts f = Stale(now);
    f.hostilesInReach = 2;
    f.standoff = true;
    return f;
}

void AStandoffPastTheBoundIsReleased()
{
    Check("standoff bound is fifteen minutes", STALE_COMBAT_STANDOFF_SECONDS == 900);
    Check("a standoff allows five yards of drift", STALE_COMBAT_STANDOFF_MOVE_YARDS == 5.0f);
    time_t since = 0;
    StaleCombatStep step;
    time_t t = T0;
    time_t standoffSince = 0;
    for (; t < T0 + STALE_COMBAT_STANDOFF_SECONDS; t += 8)
    {
        step = DecideStaleCombat(Standoff(t), since, standoffSince);
        CheckVerdict("a standoff under the bound is watched", step.verdict,
                     StaleCombatVerdict::StandoffWatching);
        since = step.emptySince;
        standoffSince = step.standoffSince;
    }
    Check("the standoff began at the first poll", since == T0 && standoffSince == T0);
    step = DecideStaleCombat(Standoff(t), since, standoffSince);
    CheckVerdict("a standoff at the bound is released", step.verdict,
                 StaleCombatVerdict::ReleaseStandoff);
    Check("the standoff release says how long it was held", step.heldSeconds == t - T0);
}

void AStandoffUnderTheBoundIsNotReleased()
{
    StaleCombatStep const step =
        DecideStaleCombat(Standoff(T0 + STALE_COMBAT_STANDOFF_SECONDS - 1), T0, T0);
    CheckVerdict("one second under the standoff bound is watched", step.verdict,
                 StaleCombatVerdict::StandoffWatching);
    Check("and the stretch is carried", step.emptySince == T0);
    // The empty-combat bound (ten minutes) does not release a standoff.
    StaleCombatStep const ten =
        DecideStaleCombat(Standoff(T0 + STALE_COMBAT_RELEASE_SECONDS), T0, T0);
    CheckVerdict("ten minutes of standoff is not enough", ten.verdict,
                 StaleCombatVerdict::StandoffWatching);
}

// Damage on either side, or a move, makes the drive say standoff=false: that
// is a fight, and it restarts the clock however long the standoff ran.
void AHurtSideOrAMoveRestartsTheStandoff()
{
    time_t since = DecideStaleCombat(Standoff(T0), 0, 0).emptySince;
    StaleCombatFacts hurt = Standoff(T0 + 840);
    hurt.standoff = false;
    StaleCombatStep step = DecideStaleCombat(hurt, since, T0);
    CheckVerdict("a blow lands: a fight", step.verdict, StaleCombatVerdict::HeldByHostile);
    Check("the fight ends the stretch", step.emptySince == 0 && step.standoffSince == 0);
    step = DecideStaleCombat(Standoff(T0 + 848), step.emptySince, step.standoffSince);
    since = step.emptySince;
    Check("a new standoff starts after it", since == T0 + 848 && step.standoffSince == T0 + 848);
    step = DecideStaleCombat(Standoff(T0 + STALE_COMBAT_STANDOFF_SECONDS), since,
                             step.standoffSince);
    CheckVerdict("fifteen minutes after the first poll is not fifteen unbroken",
                 step.verdict, StaleCombatVerdict::StandoffWatching);
}

// A move is a fight too (Grug Elder on PR 1413): the drive measures the
// character from where the stretch began, IsStandoff turns a move past
// STALE_COMBAT_STANDOFF_MOVE_YARDS into standoff=false, and the rule restarts.
void AMoveRestartsTheStandoff()
{
    using OverseerDecisions::IsStandoff;
    Check("unmoved, everyone full: a standoff", IsStandoff(2, true, 0.f));
    Check("drift inside five yards: still a standoff",
          IsStandoff(2, true, STALE_COMBAT_STANDOFF_MOVE_YARDS));
    Check("no stretch yet: nothing to have moved from", IsStandoff(1, true, -1.f));
    Check("moved past five yards: a fight",
          !IsStandoff(2, true, STALE_COMBAT_STANDOFF_MOVE_YARDS + 0.5f));
    Check("somebody hurt: a fight", !IsStandoff(2, false, 0.f));
    Check("nobody in reach: not a standoff", !IsStandoff(0, true, 0.f));

    StaleCombatStep step = DecideStaleCombat(Standoff(T0), 0, 0);
    StaleCombatFacts walked = Standoff(T0 + 800);
    walked.standoff = IsStandoff(walked.hostilesInReach, true, 12.f);
    step = DecideStaleCombat(walked, step.emptySince, step.standoffSince);
    CheckVerdict("a move ends the standoff", step.verdict, StaleCombatVerdict::HeldByHostile);
    Check("and its clock", step.emptySince == 0 && step.standoffSince == 0);
    step = DecideStaleCombat(Standoff(T0 + 808), step.emptySince, step.standoffSince);
    step = DecideStaleCombat(Standoff(T0 + STALE_COMBAT_STANDOFF_SECONDS + 1), step.emptySince,
                             step.standoffSince);
    CheckVerdict("fifteen minutes from before the move is not fifteen unbroken",
                 step.verdict, StaleCombatVerdict::StandoffWatching);
}

// The hostiles leave mid-standoff: the stretch goes on as empty combat, which
// is released on its own (shorter) bound from the same start.
void HostilesLeavingKeepTheStretch()
{
    StaleCombatStep const first = DecideStaleCombat(Standoff(T0), 0, 0);
    StaleCombatStep const step = DecideStaleCombat(Stale(T0 + STALE_COMBAT_RELEASE_SECONDS),
                                                   first.emptySince, first.standoffSince);
    CheckVerdict("no hostile left, ten minutes after a standoff began", step.verdict,
                 StaleCombatVerdict::Release);
}

// Empty combat a full-health creature walks into (Grug Elder on PR 1413):
// nine empty minutes, then a standoff. The standoff bound counts from the
// first standoff poll, so it is not released five minutes later on the
// empty minutes before the creature came.
void AStandoffAfterEmptyCombatCountsFromItsOwnStart()
{
    time_t since = 0;
    time_t standoffSince = 0;
    StaleCombatStep step;
    for (time_t t = T0; t < T0 + 9 * 60; t += 8)
    {
        step = DecideStaleCombat(Stale(t), since, standoffSince);
        since = step.emptySince;
        standoffSince = step.standoffSince;
    }
    Check("empty combat carries no standoff start", standoffSince == 0);
    time_t const arrived = T0 + 9 * 60;
    step = DecideStaleCombat(Standoff(arrived), since, standoffSince);
    CheckVerdict("the creature arrives: a standoff is watched", step.verdict,
                 StaleCombatVerdict::StandoffWatching);
    Check("the standoff starts when the creature arrives", step.standoffSince == arrived);
    since = step.emptySince;
    standoffSince = step.standoffSince;
    step = DecideStaleCombat(Standoff(T0 + STALE_COMBAT_STANDOFF_SECONDS), since, standoffSince);
    CheckVerdict("fifteen minutes after the stretch began, six into the standoff",
                 step.verdict, StaleCombatVerdict::StandoffWatching);
    step = DecideStaleCombat(Standoff(arrived + STALE_COMBAT_STANDOFF_SECONDS - 1), since,
                             standoffSince);
    CheckVerdict("one second under fifteen standoff minutes", step.verdict,
                 StaleCombatVerdict::StandoffWatching);
    step = DecideStaleCombat(Standoff(arrived + STALE_COMBAT_STANDOFF_SECONDS), since,
                             standoffSince);
    CheckVerdict("fifteen standoff minutes", step.verdict, StaleCombatVerdict::ReleaseStandoff);
    Check("the release says how long the standoff was", step.heldSeconds ==
                                                          STALE_COMBAT_STANDOFF_SECONDS);
}

// A creature that drops out of reach for one poll mid-standoff does not
// restart the standoff's own clock.
void AStandoffSurvivesAOnePollGap()
{
    StaleCombatStep step = DecideStaleCombat(Standoff(T0), 0, 0);
    time_t since = step.emptySince;
    time_t standoffSince = step.standoffSince;
    Check("a standoff from the first poll starts both clocks",
          since == T0 && standoffSince == T0);
    step = DecideStaleCombat(Stale(T0 + 300), since, standoffSince);
    CheckVerdict("a poll with nobody in reach is empty combat", step.verdict,
                 StaleCombatVerdict::Watching);
    step = DecideStaleCombat(Standoff(T0 + 308), step.emptySince, step.standoffSince);
    Check("and the standoff start is kept through it", step.standoffSince == T0);
}

// #1411 after roll 100: Zork came into combat at 2238 of 2318 health and a
// player does not regenerate in combat, so "at full health" never held and the
// standoff never began. The test is no health lost since the stretch began.
void AHurtCharacterThatLosesNothingMoreIsInAStandoff()
{
    using OverseerDecisions::IsStandoff;
    using OverseerDecisions::NoHealthLost;
    Check("first poll of a stretch: nothing to compare, unhurt", NoHealthLost(2238, 0));
    Check("2238 of 2318, unchanged: unhurt", NoHealthLost(2238, 2238));
    Check("healed a little: unhurt", NoHealthLost(2300, 2238));
    Check("one point lost: hurt", !NoHealthLost(2237, 2238));
    Check("below the highest of the stretch after a heal: hurt", !NoHealthLost(2290, 2300));
    // Zork's poll on the live realm: a creature in reach, Zork short of full
    // but steady, unmoved. With the old reading it was never a standoff.
    Check("the measured case reads as a standoff",
          IsStandoff(1, NoHealthLost(2238, 2238) && NoHealthLost(1450, 1450), 0.f));
    time_t since = 0;
    time_t standoffSince = 0;
    StaleCombatStep step;
    time_t t = T0;
    unsigned highest = 0;
    for (; t < T0 + STALE_COMBAT_STANDOFF_SECONDS; t += 8)
    {
        StaleCombatFacts f = Standoff(t);
        f.standoff = IsStandoff(1, NoHealthLost(2238, highest), 0.f);
        highest = highest > 2238 ? highest : 2238;
        step = DecideStaleCombat(f, since, standoffSince);
        since = step.emptySince;
        standoffSince = step.standoffSince;
    }
    StaleCombatFacts f = Standoff(t);
    f.standoff = IsStandoff(1, NoHealthLost(2238, highest), 0.f);
    step = DecideStaleCombat(f, since, standoffSince);
    CheckVerdict("fifteen minutes short of full health but unhurt is released", step.verdict,
                 StaleCombatVerdict::ReleaseStandoff);
}

// A FLAG THAT BLINKS (#1944). Measured on the dev realm: a member read out of
// combat for one snapshot (about five seconds) and in combat again on the
// next, so a drive that forgot it the moment it read it out restarted its
// stretch every time and never released it. The drive's books for one member
// across 8 second polls, kept the way DriveStaleCombat keeps them: a poll
// that reads it out of combat starts (or carries) the gap, and the books are
// forgotten only once ForgetStaleCombat says the gap has lasted the grace.
struct Books
{
    time_t since = 0;
    time_t standoffSince = 0;
    time_t outSince = 0;
};

StaleCombatVerdict Poll(Books& b, bool inCombat, time_t now)
{
    if (!inCombat)
    {
        if (b.outSince == 0)
            b.outSince = now;
        if (ForgetStaleCombat(b.outSince, now))
            b = Books();
        return StaleCombatVerdict::NotInCombat;
    }
    b.outSince = 0;
    StaleCombatStep const step = DecideStaleCombat(Stale(now), b.since, b.standoffSince);
    b.since = step.emptySince;
    b.standoffSince = step.standoffSince;
    return step.verdict;
}

void TheBlinkGraceIsNamed()
{
    Check("the blink grace is one minute", STALE_COMBAT_BLINK_SECONDS == 60);
    Check("in combat on the last read: nothing to forget", !ForgetStaleCombat(0, T0));
    Check("five seconds out: kept", !ForgetStaleCombat(T0, T0 + 5));
    Check("59 seconds out: kept", !ForgetStaleCombat(T0, T0 + 59));
    Check("a minute out: forgotten", ForgetStaleCombat(T0, T0 + 60));
    Check("two minutes out: forgotten", ForgetStaleCombat(T0, T0 + 120));
    Check("a gap that starts in the future: forgotten", ForgetStaleCombat(T0 + 30, T0));
}

// The ticket's case: 6 minutes in, 5 seconds out (one poll reads it out), 5
// minutes in. The stretch counts on through the blink, so the member is
// released on the first poll at or past ten minutes from where it began.
void AFiveSecondBlinkKeepsTheStretch()
{
    Books b;
    time_t t = T0;
    for (; t <= T0 + 360; t += 8)
        CheckVerdict("six minutes in is watched", Poll(b, true, t), StaleCombatVerdict::Watching);
    CheckVerdict("the blink reads out of combat", Poll(b, false, t),
                 StaleCombatVerdict::NotInCombat);
    Check("the blink keeps the stretch", b.since == T0);
    t += 8;
    StaleCombatVerdict last = StaleCombatVerdict::NotInCombat;
    time_t releasedAt = 0;
    for (time_t const end = t + 300; t <= end && releasedAt == 0; t += 8)
    {
        last = Poll(b, true, t);
        if (last == StaleCombatVerdict::Release)
            releasedAt = t;
    }
    CheckVerdict("6 minutes in, 5 seconds out, 5 minutes in is released", last,
                 StaleCombatVerdict::Release);
    Check("on the first poll at or past ten minutes from the start",
          releasedAt >= T0 + STALE_COMBAT_RELEASE_SECONDS &&
              releasedAt < T0 + STALE_COMBAT_RELEASE_SECONDS + 8);
}

// Two minutes out is a real end of combat: the books are forgotten, and the
// next stretch counts from its own start, so nine minutes after it is still
// watched and ten minutes after it is released.
void TwoMinutesOutRestartsTheStretch()
{
    Books b;
    time_t t = T0;
    for (; t <= T0 + 360; t += 8)
        Poll(b, true, t);
    time_t const outEnd = t + 120;
    for (; t <= outEnd; t += 8)
        Poll(b, false, t);
    Check("two minutes out forgets the stretch", b.since == 0);
    time_t const back = t;
    for (; t < back + 9 * 60; t += 8)
        CheckVerdict("nine minutes after two minutes out is watched", Poll(b, true, t),
                     StaleCombatVerdict::Watching);
    Check("the new stretch began on return", b.since == back);
    t = back + STALE_COMBAT_RELEASE_SECONDS;
    CheckVerdict("ten minutes after the return is released", Poll(b, true, t),
                 StaleCombatVerdict::Release);
}

// A member's pet keeps its own fight (#1944): the member's combat stop ends the
// member's references only, and the next blow between the pet and its foe puts
// the owner back in combat. Expected values are the ticket's three cases (a
// pet out of reach of its foes, a pet in a real fight, a pet a player fights),
// not read from the function.
PetFightFacts OutOfReachPetFight()
{
    PetFightFacts f;
    f.petAlive = true;
    f.foes = 2;
    return f;
}

void TheReleaseEndsAPetFightOutOfReach()
{
    Check("two foes, none in reach, no player: the pet's fight ends",
          ReleaseEndsPetFight(OutOfReachPetFight()));
}

void ARealPetFightIsLeftAlone()
{
    PetFightFacts f = OutOfReachPetFight();
    f.foesInReach = 1;
    Check("one foe in reach: a real fight, left alone", !ReleaseEndsPetFight(f));
    f = OutOfReachPetFight();
    f.playerFoes = 1;
    Check("one foe is a player's: left alone", !ReleaseEndsPetFight(f));
}

void NoPetFightIsNothingToEnd()
{
    Check("no pet: nothing to end", !ReleaseEndsPetFight(PetFightFacts()));
    PetFightFacts f = OutOfReachPetFight();
    f.foes = 0;
    Check("a pet fighting nobody: nothing to end", !ReleaseEndsPetFight(f));
    f = OutOfReachPetFight();
    f.petAlive = false;
    Check("a dead pet: nothing to end", !ReleaseEndsPetFight(f));
}

void WhoGoesHomeOnARelease()
{
    Check("aimed at the member: goes home", ReleaseSendsHome(true, false, false));
    Check("aimed at the pet whose fight ends: goes home", ReleaseSendsHome(false, true, true));
    Check("aimed at a pet left fighting: stays", !ReleaseSendsHome(false, true, false));
    Check("aimed at somebody else: stays", !ReleaseSendsHome(false, false, true));
}

// The core's combat stop does not reach the bot AI's own target (#1944): a
// hunter 95 yards under an owlbeast had the same target and the fight back
// seconds after a release, a hunter's mark reaching 100 yards. Expected values
// are from that stand and the ticket.
void ATargetOutOfReachIsLetGo()
{
    Check("an owlbeast 95 yards off: let go", ReleaseLetsGoOfTarget(true, false, 95.f));
    Check("just past the reach: let go",
          ReleaseLetsGoOfTarget(true, false, STALE_COMBAT_REACH_YARDS + 0.1f));
}

void OtherTargetsAreKept()
{
    Check("no target: nothing to let go", !ReleaseLetsGoOfTarget(false, false, 95.f));
    Check("a target in reach: a fight it may still have", !ReleaseLetsGoOfTarget(true, false, 12.f));
    Check("at the edge of the reach: kept",
          !ReleaseLetsGoOfTarget(true, false, STALE_COMBAT_REACH_YARDS));
    Check("a player's: kept", !ReleaseLetsGoOfTarget(true, true, 95.f));
}

}  // namespace

int main()
{
    TheBoundsAreTheLiveOnes();
    EmptyCombatPastTheBoundIsReleased();
    UnderTheBoundIsNotReleased();
    ALiveAttackerIsNeverReleased();
    AHostileMidStretchRestartsTheClock();
    OutOfCombatOrDeadForgets();
    AnInstancedMapIsNotJudged();
    AClockFromTheFutureRestarts();
    TheHeldLineIsBounded();
    AStandoffPastTheBoundIsReleased();
    AStandoffUnderTheBoundIsNotReleased();
    AHurtSideOrAMoveRestartsTheStandoff();
    HostilesLeavingKeepTheStretch();
    AMoveRestartsTheStandoff();
    AStandoffAfterEmptyCombatCountsFromItsOwnStart();
    AStandoffSurvivesAOnePollGap();
    AHurtCharacterThatLosesNothingMoreIsInAStandoff();
    TheBlinkGraceIsNamed();
    AFiveSecondBlinkKeepsTheStretch();
    TwoMinutesOutRestartsTheStretch();
    TheReleaseEndsAPetFightOutOfReach();
    ARealPetFightIsLeftAlone();
    NoPetFightIsNothingToEnd();
    WhoGoesHomeOnARelease();
    ATargetOutOfReachIsLetGo();
    OtherTargetsAreKept();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("a combat flag with nothing behind it is released after ten minutes\n");
    return EXIT_SUCCESS;
}
