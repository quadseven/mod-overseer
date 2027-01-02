/*
 * A follower is not held to have stalled while its leader is in the air.
 *
 * The wedge: a leader flew ahead and his followers stood where he left them for
 * the length of the flight. On the poll that saw him land each of them was
 * granted its own flight to him, and on the same poll the stall mark kept from
 * the time in the air sent him back for one of them. They flew past each other,
 * and the family never stood at one door.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else; the last check
 * reads the adapter's source.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <string>

using OverseerDecisions::FollowStallStep;
using OverseerDecisions::RatchetLimits;
using OverseerDecisions::RatchetReading;
using OverseerDecisions::RatchetState;
using OverseerDecisions::RatchetVerdict;
using OverseerDecisions::ReadFollowStall;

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

constexpr time_t POLL = 30;
constexpr time_t WINDOW = 5 * 60;
constexpr RatchetLimits LIMITS{RatchetReading::DistanceFromLastMark, 10.f, WINDOW};

// The adapter's loop for one follower: the ratchet is fed the way from the mark,
// and the mark is set anew when the step says so.
struct Follower
{
    bool seen{false};
    float mark{0.f};
    RatchetState progress;

    FollowStallStep Poll(float at, time_t now, bool leaderInFlight)
    {
        float const moved = seen ? at - mark : 0.f;
        RatchetVerdict const verdict =
            OverseerDecisions::Ratchet(progress, moved, now, LIMITS);
        FollowStallStep const step = ReadFollowStall(seen, verdict, leaderInFlight);
        if (step == FollowStallStep::Restart)
        {
            seen = true;
            mark = at;
            progress.since = now;
        }
        return step;
    }
};
} // namespace

int main()
{
    {
        Follower one;
        time_t now = 1000;
        bool stalledInTheAir = false;
        for (time_t t = 0; t < 2 * WINDOW; t += POLL)
            stalledInTheAir |= one.Poll(0.f, now += POLL, true) == FollowStallStep::Stalled;
        Check("who stands while its leader flies has not stalled", !stalledInTheAir);
        Check("nor has it on the poll that sees him land",
              one.Poll(0.f, now += POLL, false) == FollowStallStep::Waiting);

        // It gets the whole window from there, and no more than that.
        time_t const landed = now;
        FollowStallStep step = FollowStallStep::Waiting;
        while (step == FollowStallStep::Waiting && now < landed + 3 * WINDOW)
            step = one.Poll(0.f, now += POLL, false);
        Check("who goes on standing after the landing has stalled",
              step == FollowStallStep::Stalled);
        Check("a window after it, not before",
              now - landed >= WINDOW - POLL && now - landed <= WINDOW + 2 * POLL);
    }
    {
        Follower one;
        time_t now = 1000;
        FollowStallStep step = one.Poll(0.f, now, false);
        Check("the first reading is a new mark", step == FollowStallStep::Restart);
        for (time_t t = 0; t <= WINDOW + POLL; t += POLL)
            step = one.Poll(0.f, now += POLL, false);
        Check("who stands behind a leader on the ground stalls as before",
              step == FollowStallStep::Stalled);
        Check("and a step of its own is a new mark",
              one.Poll(40.f, now += POLL, false) == FollowStallStep::Restart);
        Check("from which it is not stalled",
              one.Poll(40.f, now += POLL, false) == FollowStallStep::Waiting);
    }
    {
        std::ifstream input("src/mod_overseer.cpp");
        std::string const source((std::istreambuf_iterator<char>(input)), {});
        auto const read = source.find("OverseerDecisions::ReadFollowStall(stall.seen, progress,");
        auto const flight = source.find("leader->IsInFlight()", read);
        auto const kept = source.find("stall.stalled = step == ", read);
        auto const walk = source.find("DriveCatchUp(p, leader, rosterLeaderName);", read);
        Check("the follow loop reads the stall with the leader's flight in it",
              read != std::string::npos && flight < kept && kept < walk &&
                  walk != std::string::npos);
    }

    if (failures)
        return 1;
    std::printf("ok\n");
    return 0;
}
