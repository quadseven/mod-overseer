/*
 * RUNG 2 of the off-mesh ladder must not hearth a grouped follower to a bind
 * farther from its family leader than the follower stands, and must not
 * hearth a member whose off-mesh episode began with this module's own
 * airborne set-down (mod-overseer#1936).
 *
 * The measured case: a follower converged on foot to within yards of its
 * leader, the airborne guard set it down off the mesh, and RUNG 2 hearthed
 * it to a bind some 3,940 yards from that leader. The walk back restarted
 * from there and the family stayed split. The bridge's strand-hearth
 * decision refuses that stone at every age (bind_farther); this ladder
 * never applied the test.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdint>
#include <cstdio>

using namespace OverseerDecisions;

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

StallRecoveryLimits const LIM{};

// A walker standing off the mesh at the origin, no polygon within walk
// reach, stone ready and bound on its own map: the facts that reach the
// hearth rung when nothing refuses it.
StallRecoveryFacts Due(std::int64_t now)
{
    StallRecoveryFacts f;
    f.footing = StallFooting::OffMesh;
    f.now = now;
    f.x = 0.f;
    f.y = 0.f;
    f.nearestPolygonYards = 40.f;  // past the walk rung's reach
    f.walkSafe = false;
    f.hasStone = true;
    f.stoneReady = true;
    f.bindMap = 0;
    f.currentMap = 0;
    f.hearthPending = false;
    f.stillRule = true;
    return f;
}

// Feed releases until the quick rule makes the streak due, then read the
// verdict at the due release with the caller's facts applied.
StallRecoveryVerdict VerdictAtDue(StallRecoveryState& s, StallRecoveryFacts due)
{
    std::int64_t const t0 = 1000;
    for (int i = 0; i < 3; ++i)
    {
        StallRecoveryFacts f = due;
        f.now = t0 + i * 60;
        StallRecoveryStep(s, f, LIM);
    }
    due.now = t0 + 400;  // stood still past the quick rule's window
    return StallRecoveryStep(s, due, LIM);
}

void ABindWithNoLeaderKnownStillHearths()
{
    StallRecoveryState s;
    StallRecoveryVerdict const v = VerdictAtDue(s, Due(0));
    Check("no leader known: the hearth rung still fires",
          v.action == StallRecoveryAction::Hearth);
    Check("no leader known: the escalation is spent", s.escalated);
}

void ABindFartherFromTheLeaderIsRefused()
{
    StallRecoveryState s;
    StallRecoveryFacts f = Due(0);
    f.hasFamilyLeader = true;
    f.leaderX = 100.f;  // the leader stands 100 yards off
    f.leaderY = 0.f;
    f.bindX = -3900.f;  // the bind is some 4,000 yards from the leader
    f.bindY = 0.f;
    StallRecoveryVerdict const v = VerdictAtDue(s, f);
    Check("bind farther than the walker stands: no hearth",
          v.action != StallRecoveryAction::Hearth);
    Check("bind farther: the refusal is said, not silent",
          v.action == StallRecoveryAction::SayNoRecovery);
    Check("bind farther: the rung is not spent", !s.escalated);

    // The same streak, read again with the bind now nearer the leader than
    // the walker stands: the unspent rung fires.
    f.bindX = 90.f;
    f.now = 2000;
    StallRecoveryVerdict const later = StallRecoveryStep(s, f, LIM);
    Check("the unspent rung fires when the bind is the nearer point",
          later.action == StallRecoveryAction::Hearth);
}

void ARefusalIsSaidOnceOnTheBoundedCadence()
{
    StallRecoveryState s;
    StallRecoveryFacts f = Due(0);
    f.hasFamilyLeader = true;
    f.leaderX = 100.f;
    f.leaderY = 0.f;
    f.bindX = -3900.f;
    f.bindY = 0.f;
    Check("the first refusal is said",
          VerdictAtDue(s, f).action == StallRecoveryAction::SayNoRecovery);
    // A due reading inside the say window: refused again, but silently.
    f.now = 2000;
    Check("a refusal inside the cadence is silent",
          StallRecoveryStep(s, f, LIM).action == StallRecoveryAction::Backoff);
    Check("and the rung is still unspent", !s.escalated);
}

void ABindNearerTheLeaderStillHearths()
{
    StallRecoveryState s;
    StallRecoveryFacts f = Due(0);
    f.hasFamilyLeader = true;
    f.leaderX = 100.f;
    f.leaderY = 0.f;
    f.bindX = 90.f;  // 10 yards from the leader; the walker stands 100 off
    f.bindY = 0.f;
    StallRecoveryVerdict const v = VerdictAtDue(s, f);
    Check("bind nearer the leader than the walker: the hearth fires",
          v.action == StallRecoveryAction::Hearth);
}

void ASetDownEpisodeIsRefusedEvenWithANearBind()
{
    StallRecoveryState s;
    StallRecoveryFacts f = Due(0);
    f.hasFamilyLeader = true;
    f.leaderX = 100.f;
    f.leaderY = 0.f;
    f.bindX = 90.f;
    f.bindY = 0.f;
    f.offMeshFromAirborneSetDown = true;
    StallRecoveryVerdict const v = VerdictAtDue(s, f);
    Check("a set-down episode: no hearth, even with a near bind",
          v.action != StallRecoveryAction::Hearth);
    Check("a set-down episode: the refusal is said, not silent",
          v.action == StallRecoveryAction::SayNoRecovery);
    Check("a set-down episode: the rung is not spent", !s.escalated);
}

void TheWalkRungIsNotRefused()
{
    // Bind farther AND a set-down episode, but a safe polygon within reach:
    // the walk rung is the recovery, and neither refusal touches it.
    StallRecoveryState s;
    StallRecoveryFacts f = Due(0);
    f.nearestPolygonYards = 6.f;
    f.walkSafe = true;
    f.hasFamilyLeader = true;
    f.leaderX = 100.f;
    f.leaderY = 0.f;
    f.bindX = -3900.f;
    f.bindY = 0.f;
    f.offMeshFromAirborneSetDown = true;
    StallRecoveryVerdict const v = VerdictAtDue(s, f);
    Check("a safe polygon in reach: the walk rung still fires",
          v.action == StallRecoveryAction::WalkToMesh);
}
}  // namespace

int main()
{
    ABindWithNoLeaderKnownStillHearths();
    ABindFartherFromTheLeaderIsRefused();
    ARefusalIsSaidOnceOnTheBoundedCadence();
    ABindNearerTheLeaderStillHearths();
    ASetDownEpisodeIsRefusedEvenWithANearBind();
    TheWalkRungIsNotRefused();
    if (failures)
        std::printf("off-mesh rung2 bind guard: %d failures\n", failures);
    else
        std::printf("off-mesh rung2 bind guard: ok\n");
    return failures ? 1 : 0;
}
