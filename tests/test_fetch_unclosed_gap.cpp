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
using OverseerDecisions::PickFetchTarget;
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

    // A stalled walk back in the blind band - past the gathered line
    // (FOLLOW_CATCH_UP_YARDS = 500), inside the foot limit
    // (CATCH_UP_FOOT_LIMIT_YARDS = 1500) - is fetched, not skipped.
    {
        WalkBackState state;
        bool stalled = false;
        for (int i = 0; i <= 2 * 120 + 5; ++i)
        {
            time_t const now = 1000 + i * 5;
            stalled = WalkBackNotClosing(state, true, 1400.f, now, WALK);
        }
        Check("a stalled walk back past the gathered line is fetched",
              stalled && Pick(1400.f, stalled) == "a");
        Check("a stalled walk back inside the gathered line is not fetched",
              stalled && Pick(400.f, stalled).empty());
    }

    if (failures)
        return 1;
    std::printf("ok\n");
    return 0;
}
