/*
 * A walk the overseer ordered outlives the end of the module's own town trip
 * (#1958).
 *
 * The case, from the dev realm on 2026-12-22 (UTC): the module opened a town
 * trip to a 'vendor' for one family at 09:15:51. The overseer's own errand, a
 * walk to a mailbox, was in the leader's column and he was walking it. At
 * 09:35:51 the trip's 1,200 s ran out, and its end let go of the leader's aim
 * although the trip had never claimed it. That was kept as a landing, so each
 * time the overseer asked for the same walk again, from 09:36:05 to 09:40:12,
 * it was refused as "let go of" for up to 15 minutes.
 *
 * TripEnds and DriveReleases below are the two adapter bodies these rules sit
 * in (TravelAimBook::ReleaseTownTripAim and ReleaseImpl), with the wiring
 * pinned by test_raid_town_trip_source.cpp.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_movement_ownership.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>

using OverseerDecisions::LandedErrand;
using OverseerDecisions::TravelOwner;
using OverseerMovement::ClaimAnswer;
using OverseerMovement::InMemoryAimColumn;
using OverseerMovement::MovementOwnership;
using OverseerMovement::ReleaseResult;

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

// Seconds of the day, UTC, as the ticket gives them.
constexpr std::time_t At(int hour, int minute, int second)
{
    return hour * 3600 + minute * 60 + second;
}

constexpr std::time_t TRIP_OPENS = At(9, 15, 51);
constexpr std::time_t TRIP_ENDS = At(9, 35, 51);
constexpr std::time_t FIRST_ASKED_AGAIN = At(9, 36, 5);
constexpr std::time_t LAST_ASKED_AGAIN = At(9, 40, 12);
constexpr std::int64_t LANDED_SECONDS = 15 * 60;  // the ticket's fifteen minutes
constexpr std::time_t GRACE = 45;

char const* const LEADER = "Leader";
char const* const MAILBOX = "at:0:-7459.8,-2201.6,165.4";
char const* const COUNTER = "vendor";

struct Rig
{
    InMemoryAimColumn column;
    MovementOwnership wheel{column, GRACE};
    // What the travel drive is walking, and what it was let go of.
    std::string driving;
    std::string landed;
    std::time_t landedAt{0};

    // The overseer writes the roster column itself, with no claim here.
    void OverseerWrites(char const* aim) { column.columns[LEADER] = aim; }

    ClaimAnswer TripClaims(std::time_t now)
    {
        return wheel.Claim(LEADER, COUNTER, TravelOwner::TownTrip, driving == COUNTER, now).answer;
    }

    void DriveReleases(std::time_t now)
    {
        ReleaseResult const released = wheel.Release(LEADER, now);
        landed.clear();
        OverseerDecisions::ReleaseLandingFacts facts;
        facts.anyClaim = released.anyClaim;
        facts.driving = driving;
        facts.standing = released.standing;
        if (!released.fence.empty() && OverseerDecisions::ReleaseLandsAim(facts))
        {
            landed = released.standing;
            landedAt = now;
        }
        driving.clear();
    }

    void TripEnds(std::time_t now)
    {
        TravelOwner owner{};
        bool const held = wheel.ClaimedBy(LEADER, COUNTER, owner);
        if (!OverseerDecisions::TownTripMayRelease(held, owner))
            return;
        if (held && column.columns[LEADER] != COUNTER)
            wheel.ForgetLeftover(LEADER, COUNTER);
        else
            DriveReleases(now);
    }

    bool Refused(std::time_t now)
    {
        return OverseerDecisions::LandedErrandStep(landed, column.columns[LEADER], false, false,
                                                   static_cast<std::int64_t>(now - landedAt),
                                                   LANDED_SECONDS) == LandedErrand::StandDown;
    }
};

// The recorded case.
void TheOverseersWalkStandsWhenTheTripRunsOut()
{
    Rig r;
    r.OverseerWrites(MAILBOX);
    r.driving = MAILBOX;
    Check("the trip's counter is refused while the overseer's walk is in the column",
          r.TripClaims(TRIP_OPENS) == ClaimAnswer::Fenced);

    r.TripEnds(TRIP_ENDS);
    Check("the overseer's aim is still in the column", r.column.columns[LEADER] == MAILBOX);
    Check("he is still walking it", r.driving == MAILBOX);
    Check("the trip's end is not a hand-back of a walk it never had",
          !r.wheel.WithinHandbackGrace(LEADER, TRIP_ENDS + 1));
    Check("asked again at 09:36:05, it is not refused", !r.Refused(FIRST_ASKED_AGAIN));
    Check("asked again at 09:40:12, it is not refused", !r.Refused(LAST_ASKED_AGAIN));
}

// The same end for another leader at 10:05: the overseer's errand was the same
// word the trip uses, already being walked, so the trip rode on it unclaimed.
void TheOverseersOwnCounterErrandStandsToo()
{
    Rig r;
    r.OverseerWrites(COUNTER);
    r.driving = COUNTER;
    Check("the trip finds its counter already being walked",
          r.TripClaims(TRIP_OPENS) == ClaimAnswer::AlreadyDriving);
    r.TripEnds(TRIP_ENDS);
    Check("the overseer's counter errand is still walked",
          r.column.columns[LEADER] == COUNTER && r.driving == COUNTER);
    Check("and is not refused", !r.Refused(TRIP_ENDS + 5));
}

// The overseer wrote over the trip's own aim while the trip was open: what
// stands is the overseer's, and the trip's claim does not outlive the trip.
void AnAimWrittenOverTheTripsStands()
{
    Rig r;
    Check("the trip claims an empty column", r.TripClaims(TRIP_OPENS) == ClaimAnswer::Written);
    r.OverseerWrites(MAILBOX);
    r.driving = MAILBOX;
    r.TripEnds(TRIP_ENDS);
    Check("the newer aim stands and is walked",
          r.column.columns[LEADER] == MAILBOX && r.driving == MAILBOX);
    Check("and is not refused", !r.Refused(FIRST_ASKED_AGAIN));
    Check("the trip's claim is gone with the trip", !r.wheel.HoldsClaim(LEADER, COUNTER));
}

// The trip's own aim, released as before.
void TheTripsOwnAimIsGivenBack()
{
    Rig r;
    r.TripClaims(TRIP_OPENS);
    r.driving = COUNTER;
    r.TripEnds(TRIP_ENDS);
    Check("the trip's own aim is cleared", r.column.columns[LEADER].empty());
    Check("its claim is gone", !r.wheel.HoldsClaim(LEADER, COUNTER));
    Check("its walk is over", r.driving.empty());
    Check("the hand-back clock is stamped", r.wheel.WithinHandbackGrace(LEADER, TRIP_ENDS + 1));
}

// An aim the travel drive itself finished with is refused for its fifteen
// minutes, and a trip that ends in between does not cut that short.
void AReachedAimIsStillRefusedForItsFifteenMinutes()
{
    std::time_t const reached = At(9, 30, 0);
    Rig r;
    r.OverseerWrites(MAILBOX);
    r.driving = MAILBOX;
    r.DriveReleases(reached);
    Check("a reached aim is refused at once", r.Refused(reached + 5));
    r.TripEnds(TRIP_ENDS);
    Check("and still after the trip has ended", r.Refused(FIRST_ASKED_AGAIN));
    Check("to the last second of the fifteen minutes", r.Refused(At(9, 44, 59)));
    Check("and not after them", !r.Refused(At(9, 45, 0)));
}
}  // namespace

int main()
{
    TheOverseersWalkStandsWhenTheTripRunsOut();
    TheOverseersOwnCounterErrandStandsToo();
    AnAimWrittenOverTheTripsStands();
    TheTripsOwnAimIsGivenBack();
    AReachedAimIsStillRefusedForItsFifteenMinutes();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("the overseer's walk outlives the module's town trip\n");
    return EXIT_SUCCESS;
}
