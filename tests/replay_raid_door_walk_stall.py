"""Replay the raid head's ASSEMBLE door-walk stall watch anchors (wow-overseer #1788).

Extracts the watch and decision anchors from src/mod_overseer.cpp and
src/overseer_decisions.h and asserts they are present. On main the anchors are
absent, so this replay exits nonzero: that is the failing replay test. Runs in
the decisions lane with no compiler, so it can gate locally before hosted CI
runs the full adapter replay.
"""

import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text()


class RaidDoorWalkStallReplayTest(unittest.TestCase):
    def test_watch_anchors_present_in_source(self):
        source = read("src/mod_overseer.cpp")
        watch_start = source.index("bool const claimed =")
        seat_walks = source.index(
            "if (!run.seatsWalking.empty() || run.seatsToDoor || step.aimSeats ||",
            watch_start,
        )
        watch = source[watch_start:seat_walks]
        # The watch starts at the claim line in DriveRaidRun's aimStaging/aimDoor block.
        self.assertIn("bool const claimed =", watch)
        self.assertIn(
            "_travelAims.Claim(roster.leader, aim, OverseerDecisions::TravelOwner::Run);",
            watch,
        )
        self.assertIn(
            "claimed && run.phase == OverseerDecisions::RaidRunPhase::Assemble",
            watch,
        )
        self.assertIn("!facts.headAssembled", watch)
        # The sent witness is the owned claim plus the pinned dispatch.
        self.assertIn("state.pinned", watch)
        self.assertIn("_travelAims.RunOwns(", watch)
        # The re-issue flag is set only on the Reissue verdict.
        self.assertIn("state.reissue = true;", watch)
        self.assertIn("run.doorWalkReissued = true;", watch)
        # Both log phrases (fragments, split across lines).
        self.assertIn("re-issuing once this", watch)
        self.assertIn("refusal pointing at the run's own", watch)
        # The cause classifier and verdict are called.
        self.assertIn("RaidDoorWalkStallCauseOf(", watch)
        self.assertIn("RaidDoorWalkStallVerdict(", watch)
        self.assertIn(
            "OverseerDecisions::RAID_DOOR_WALK_STALL_SECONDS", watch
        )
        # Deliberately no refusal fence write inside the watch block.
        self.assertNotIn("_travelAims.Refuse(", watch)
        self.assertNotIn("Refuse(name,", watch)

    def test_state_fields_present(self):
        source = read("src/mod_overseer.cpp")
        start = source.index("struct RaidRunState")
        state = source[start : start + 1200]
        for field in (
            "doorWalkAim",
            "doorWalkAnchorX",
            "doorWalkAnchorY",
            "doorWalkAnchorZ",
            "doorWalkSince",
            "doorWalkReissued",
            "doorWalkRefusalSaid",
        ):
            self.assertIn(field, state, f"RaidRunState missing field {field}")

    def test_stall_clock_starts_at_real_dispatch_not_at_claim(self):
        """An owned-but-unpinned aim must not start the stall clock. The clock
        (`doorWalkSince`) must only be assigned when the walk is dispatched
        (`state.pinned && RunOwns`, i.e. `sent` is true). A head that stays
        unsent for five minutes must get a fresh five-minute window on first
        dispatch, not an immediate re-issue.
        """
        source = read("src/mod_overseer.cpp")
        watch_start = source.index("bool const claimed =")
        seat_walks = source.index(
            "if (!run.seatsWalking.empty() || run.seatsToDoor || step.aimSeats ||",
            watch_start,
        )
        watch = source[watch_start:seat_walks]
        # The sent witness is computed in the watch.
        self.assertIn("bool const sent =", watch)
        # The clock assignment must be gated by `if (sent)`: an unsent aim never
        # starts the stall clock. On the unfixed code the clock is assigned at
        # claim time, so an unsent head gets an immediate re-issue on first
        # dispatch.
        self.assertIn("if (sent)", watch)
        if_sent = watch.index("if (sent)")
        first_clock = watch.index("run.doorWalkSince = now;")
        self.assertLess(
            if_sent,
            first_clock,
            "the stall clock must start only when the walk is sent (at "
            "dispatch), not when the aim is merely claimed",
        )

    def test_header_seam_present(self):
        header = read("src/overseer_decisions.h")
        for decl in (
            "RAID_DOOR_WALK_STALL_SECONDS",
            "RAID_DOOR_WALK_STALL_MOVE_YARDS",
            "RaidDoorWalkStall",
            "RaidDoorWalkStallFacts",
            "RaidDoorWalkStallVerdict",
            "RaidDoorWalkStallCause",
            "RaidDoorWalkStallCauseOf",
        ):
            self.assertIn(decl, header, f"header missing declaration {decl}")


if __name__ == "__main__":
    unittest.main()
