/*
 * A member that keeps moving but gets no nearer its leader does not hold the
 * fetch off for ever (wow-overseer#3537).
 *
 * A grouped follower stood thousands of yards from a leader who cycled through
 * town trips and short regroups. It moved, so the follow stall never read, and
 * it was not held, so the fetch counted it as walking back and picked nobody.
 * It was past the regroup cap too, so nobody waited for it.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <string>

using OverseerDecisions::FetchCandidate;
using OverseerDecisions::FetchLimits;
using OverseerDecisions::FetchFacts;
using OverseerDecisions::FetchStep;
using OverseerDecisions::PickFetchTarget;
using OverseerDecisions::ReadFetch;
using OverseerDecisions::WalkBackLimits;
using OverseerDecisions::WalkBackNotClosing;
using OverseerDecisions::WalkBackState;

namespace
{
int failures = 0;

void Check(char const* what, bool holds)
{
    if (holds)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

constexpr WalkBackLimits WALK{500.f, 100.f, 1500.f, 600};
constexpr FetchLimits FETCH{1500.f, 500.f, 20 * 60};

std::string Pick(float yards, bool notClosing)
{
    FetchCandidate member;
    member.name = "a";
    member.seen = true;
    member.sameMap = true;
    member.alive = true;
    member.yards = yards;
    member.stalledWalkingBack = notClosing;
    // The leader is not waiting for it: past the regroup cap, regrouping is false.
    return PickFetchTarget({member}, FETCH, false);
}
} // namespace

int main()
{
    // The leader alternates a short errand with a regroup poll while this
    // eligible follower remains 1400 yards back. Neither turn closes the gap.
    // After two stall windows the fetch owns it until the gathered line, not
    // merely the foot limit which it is already inside.
    {
        WalkBackState state;
        bool stalled = false;
        for (int turn = 0; turn <= 240; ++turn)
        {
            time_t const now = 1000 + turn * 5;
            bool const regrouping = turn % 2 == 0;
            stalled = WalkBackNotClosing(state, true, 1400.f, now, WALK);
            if (now <= 1600)
                Check("the first window keeps the walk", !stalled);
            if (regrouping)
                Check("regroup never starts a competing fetch",
                      PickFetchTarget({FetchCandidate{"a", true, true, true, false, false,
                                                      false, 1400.f, false, false, stalled}},
                                      FETCH, true).empty());
        }
        Check("two windows name the separated follower", stalled && Pick(1400.f, stalled) == "a");
        FetchFacts facts;
        facts.leaderFree = true;
        facts.targetFetchable = true;
        facts.targetYards = 1400.f;
        facts.targetNeedsGathering = true;
        Check("1400 yards is still separated", ReadFetch(facts, FETCH) == FetchStep::Continue);
        facts.targetYards = 500.f;
        Check("the owner hands off at the gathered line", ReadFetch(facts, FETCH) == FetchStep::Arrived);
        facts.targetYards = 1400.f;
        // The leader's own short errand alternates with regroup. Neither
        // changes this recovery's start time or makes 1400 count as arrival.
        time_t const elapsedTurns[] = {120, 300, 420, 780, 900};
        for (time_t elapsed : elapsedTurns)
        {
            facts.fetchingForSeconds = elapsed;
            Check("short errands keep one bounded recovery", ReadFetch(facts, FETCH) == FetchStep::Continue);
        }
        facts.fetchingForSeconds = FETCH.ceilingSeconds;
        Check("an unclosed gap ends at its ceiling", ReadFetch(facts, FETCH) == FetchStep::GiveUp);

        // A lethal-leg hold still requires the leader beside the follower,
        // even if its distance is already inside the ordinary gathered line.
        FetchLimits const lethal{1500.f, 500.f, 20 * 60, 100.f};
        FetchCandidate hazardous{"hazardous", true, true, true, false, true,
                                 false, 400.f, false, false, true};
        Check("lethal leg keeps its beside-leader arrival",
              PickFetchTarget({hazardous}, lethal, false) == "hazardous");
        facts.fetchingForSeconds = 0;
        facts.targetYards = 400.f;
        facts.targetHeldOffLethalLeg = true;
        Check("lethal leg does not arrive at the gathered line",
              ReadFetch(facts, lethal) == FetchStep::Continue);
    }
    // The gap wanders with the leader's errands and never beats its nearest by
    // the margin. Within the window the walk is trusted; after it, fetched.
    {
        WalkBackState state;
        float const gaps[] = {6000.f, 6300.f, 5950.f, 6400.f, 6050.f};
        bool stalled = false;
        for (int i = 0; i <= 125; ++i)
        {
            time_t const now = 1000 + i * 5;
            stalled = WalkBackNotClosing(state, true, gaps[i % 5], now, WALK);
            if (now - 1000 <= 600)
                Check("a walk is trusted for a whole window",
                      !stalled && Pick(gaps[i % 5], stalled).empty());
        }
        Check("a walk that never gets nearer reads as not closing", stalled);
        Check("and it is gone back for", Pick(6000.f, stalled) == "a");
    }

    // A walk that really closes is never called stalled.
    {
        WalkBackState state;
        bool ever = false;
        for (int i = 0; i <= 200; ++i)
            ever = WalkBackNotClosing(state, true, 6000.f - i * 25.f, 1000 + i * 5, WALK) || ever;
        Check("a closing walk is waited for", !ever);
    }

    // The leader hearths: the wider gap is a new walk, not an old failure.
    {
        WalkBackState state;
        for (time_t now = 1000; now <= 1600; now += 5)
            WalkBackNotClosing(state, true, 700.f, now, WALK);
        Check("a leap restarts the window",
              !WalkBackNotClosing(state, true, 9000.f, 1605, WALK));
    }

    // Unread for a window, ended, or gathered: the walk is forgotten.
    {
        WalkBackState state;
        WalkBackNotClosing(state, true, 3000.f, 1000, WALK);
        Check("a long silence restarts the window",
              !WalkBackNotClosing(state, true, 3000.f, 5000, WALK));
        WalkBackNotClosing(state, false, 3000.f, 5005, WALK);
        Check("a walk that ended is forgotten", state.polledAt == 0 && !state.nearest.seen);
        Check("a gathered member is never not closing",
              !WalkBackNotClosing(state, true, 400.f, 9000, WALK));
    }

    if (failures)
        return 1;
    std::printf("ok\n");
    return 0;
}
