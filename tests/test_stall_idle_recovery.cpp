// A head standing off the mesh with no walked errand still reaches the bounded
// recovery. The step only runs on a no-progress release; once the aim is backed
// off or held, no release comes, so an armed streak must be reachable without
// one (StallRecoveryIdleDue).

#include "overseer_decisions.h"

#include <cstdio>

using namespace OverseerDecisions;

namespace
{
int failures = 0;

void Check(bool ok, char const* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

StallRecoveryFacts Off(std::int64_t now)
{
    StallRecoveryFacts f;
    f.footing = StallFooting::OffMesh;
    f.now = now;
    f.x = 10.f;
    f.y = 20.f;
    f.nearestPolygonYards = 5.f;
    f.walkSafe = true;
    return f;
}
}  // namespace

int main()
{
    StallRecoveryLimits const lim;
    StallRecoveryState s;

    Check(!StallRecoveryIdleDue(s, 10.f, 20.f, 1000, lim, 60), "no streak: not due");

    // Releases at the start, then the errand is backed off and none follow.
    StallRecoveryStep(s, Off(1000), lim);
    StallRecoveryStep(s, Off(1060), lim);
    StallRecoveryStep(s, Off(1120), lim);
    Check(!StallRecoveryIdleDue(s, 10.f, 20.f, 1200, lim, 60), "armed releases but under the hour: not due");
    Check(StallRecoveryIdleDue(s, 10.f, 20.f, 1000 + lim.seconds, lim, 60),
          "an hour at the spot with no further release: due");
    Check(!StallRecoveryIdleDue(s, 10.f, 20.f, 1000 + lim.seconds + 10, lim, 60),
          "asked again inside the interval: not due");

    // The idle reading runs the step like a release and reaches the rung.
    StallRecoveryVerdict const v = StallRecoveryStep(s, Off(1000 + lim.seconds + 70), lim);
    Check(v.action == StallRecoveryAction::WalkToMesh, "the idle reading reaches rung 1");
    Check(!StallRecoveryIdleDue(s, 10.f, 20.f, 1000 + lim.seconds + 200, lim, 60),
          "escalated streak is not due again");

    // THE WALK DID NOT HOLD: the next errand led the walker back to the same spot.
    {
        auto const at = [](std::int64_t now, bool ready = true)
        {
            StallRecoveryFacts f = Off(now);
            f.stillRule = true;
            f.hasStone = true;
            f.stoneReady = ready;
            return f;
        };
        auto const onMesh = [&](std::int64_t now)
        {
            StallRecoveryFacts f = at(now);
            f.footing = StallFooting::OnMeshConnected;
            return f;
        };
        using Act = StallRecoveryAction;
        StallRecoveryState walked;
        for (int i = 0; i < 3; ++i)
            StallRecoveryStep(walked, at(1000 + i * 60), lim);
        Check(StallRecoveryStep(walked, at(1300), lim).action == Act::WalkToMesh,
              "standing still for five minutes: it walks to the mesh");
        Check(!StallRecoveryHoldsErrand(walked, 10.f, 20.f, 1310, lim),
              "after the walk its errands are not held");

        // Read on the mesh or not, the stone follows a new stand of five minutes.
        for (bool seenOnMesh : {false, true})
        {
            StallRecoveryState s2 = walked;
            if (seenOnMesh)
                StallRecoveryStep(s2, onMesh(1305), lim);
            for (std::int64_t t = 1400; t < 1700; t += 60)
                Check(StallRecoveryStep(s2, at(t), lim).action == Act::Backoff,
                      "back at the spot for less than five minutes: nothing yet");
            StallRecoveryVerdict const stone = StallRecoveryStep(s2, at(1700), lim);
            Check(stone.action == Act::Hearth, "five minutes back at the spot: the stone");
            Check(stone.standSeconds == 300, "counted from the first reading back");
            Check(stone.reason.find("walked to the mesh from here") != std::string::npos,
                  "and the reason names the walk");
            Check(StallRecoveryStep(s2, at(1760), lim).action == Act::Backoff, "once");
        }

        // Nobody releases it: the idle look finds the stand by itself.
        StallRecoveryState quiet = walked;
        std::int64_t stoneAt = 0;
        for (std::int64_t t = 1310; t < 3000 && !stoneAt; t += 10)
            if (StallRecoveryIdleDue(quiet, 10.f, 20.f, t, lim, 60) &&
                StallRecoveryStep(quiet, at(t), lim).action == Act::Hearth)
                stoneAt = t;
        Check(stoneAt >= 1900 && stoneAt <= 1960, "without a release: the look, then five minutes");

        // On the mesh near the spot: one look, and no more.
        StallRecoveryState fine = walked;
        int looks = 0;
        for (std::int64_t t = 1310; t < 6000; t += 10)
            if (StallRecoveryIdleDue(fine, 10.f, 20.f, t, lim, 60))
            {
                ++looks;
                Check(StallRecoveryStep(fine, onMesh(t), lim).action == Act::Backoff, "nothing");
            }
        Check(looks == 1, "a walker on the mesh is looked at once");

        // Away for a long time, then one reading at the spot: no stone, and after
        // five minutes of standing there the walk again, for the hour is over.
        StallRecoveryState later = walked;
        Check(StallRecoveryStep(later, at(9000), lim).action == Act::Backoff,
              "away two hours, one reading back: nothing");
        for (std::int64_t t = 9060; t < 9300; t += 60)
            StallRecoveryStep(later, at(t), lim);
        Check(StallRecoveryStep(later, at(9300), lim).action == Act::WalkToMesh,
              "then five minutes still: the walk, a new stand from the start");
        StallRecoveryState soon = walked;
        Check(StallRecoveryStep(soon, at(4000), lim).action == Act::Backoff,
              "inside the hour one reading back is nothing either");

        // Near its leader with a bind farther off, the stone is refused for the stand's
        // first hour. The walk does not come back before that hour is over.
        StallRecoveryState held = walked;
        std::int64_t heldStone = 0;
        int walks = 0;
        for (std::int64_t t = 1400; t < 9000 && !heldStone; t += 60)
        {
            StallRecoveryFacts f = at(t);
            f.hasFamilyLeader = true;
            f.leaderX = 110.f;
            f.leaderY = 20.f;
            f.bindX = 5000.f;
            f.bindY = 20.f;
            Act const a = StallRecoveryStep(held, f, lim).action;
            walks += a == Act::WalkToMesh;
            if (a == Act::Hearth)
                heldStone = t;
        }
        Check(walks == 0, "no second walk in one stand");
        Check(heldStone == 1400 + lim.seconds, "the stone at the stand's hour");

        // The stone is not ready: said, and used once it is.
        StallRecoveryState cooling = walked;
        for (std::int64_t t = 1400; t < 1700; t += 60)
            StallRecoveryStep(cooling, at(t, false), lim);
        Check(StallRecoveryStep(cooling, at(1700, false), lim).action == Act::SayNoRecovery,
              "without a stone it is said");
        Check(StallRecoveryStep(cooling, at(1760), lim).action == Act::Hearth,
              "and the stone is used once it is ready");
    }

    // Moved away: not stuck there any more.
    StallRecoveryState m;
    for (int i = 0; i < 3; ++i)
        StallRecoveryStep(m, Off(1000 + i * 60), lim);
    Check(!StallRecoveryIdleDue(m, 500.f, 500.f, 1000 + lim.seconds, lim, 60), "moved: not due");

    // Fewer releases than the minimum never fire on time alone.
    StallRecoveryState few;
    StallRecoveryStep(few, Off(1000), lim);
    Check(!StallRecoveryIdleDue(few, 10.f, 20.f, 1000 + lim.seconds * 2, lim, 60),
          "too few releases: not due");

    if (failures == 0)
        std::printf("ok\n");
    return failures ? 1 : 0;
}
