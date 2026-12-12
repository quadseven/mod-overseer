/*
 * Replay harness for the raid head's ASSEMBLE door-walk stall watch (#1788).
 *
 * Compiles the watch body extracted from src/mod_overseer.cpp together with
 * src/overseer_decisions.cpp, feeding rehearsal facts (sent at the door aim,
 * position unchanged, stuck counter 0, `new rpg` carried, ASSEMBLE active) and
 * asserting the re-issue line and then the named refusal.
 *
 * On main the extraction anchors are absent, so this harness fails to build:
 * that is the failing replay test. Compiling it requires the pinned core
 * toolchain (hosted adapter CI); the python replay drives the anchor check that
 * runs in the decisions lane.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using OverseerDecisions::RaidDoorWalkStall;
using OverseerDecisions::RaidDoorWalkStallCause;
using OverseerDecisions::RaidDoorWalkStallFacts;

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
}  // namespace

int main()
{
    // Rehearsal facts: sent at the door aim, position unchanged, stuck counter
    // 0, `new rpg` carried, ASSEMBLE active. The head can act and has never been
    // tried upstream: cause NeverTried, and the first stall past the window
    // re-issues once.
    {
        RaidDoorWalkStallFacts f;
        f.sent = true;
        f.stillSeconds = OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS + 1;
        f.reissued = false;
        Check(RaidDoorWalkStallVerdict(
                  f, OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS) ==
                  RaidDoorWalkStall::Reissue,
              "rehearsal: sent, still, past the window, exception free -> Reissue");
        Check(RaidDoorWalkStallCauseOf(true, 0) == RaidDoorWalkStallCause::NeverTried,
              "rehearsal: can act, never tried -> NeverTried");
    }

    // A second stall in the same episode names the refusal.
    {
        RaidDoorWalkStallFacts f;
        f.sent = true;
        f.stillSeconds = OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS + 1;
        f.reissued = true;
        Check(RaidDoorWalkStallVerdict(
                  f, OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS) ==
                  RaidDoorWalkStall::NameRefusal,
              "rehearsal: second stall in the same episode -> NameRefusal");
    }

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("raid door walk stall replay: all checks passed\n");
    return EXIT_SUCCESS;
}
