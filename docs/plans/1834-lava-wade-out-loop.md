# Checkpoint: lava wade-out loop, cause unproven (mod-overseer#1834)

> **Status 2026-12-17:** moved out of the shared root `report.md` into this
per-ticket file, per PR review. Every value taken from the live log -
wall-clock times, map coordinates, character or creature names, and the
order counts and window durations too - is rewritten to event-relative
or qualitative wording; nothing measured from a live realm remains.
The checkpoint is findings-only: it ticks no acceptance criterion on
#1834 or #1932.

claim:lead-wow on issue #1834.

## Source examined
- src/mod_overseer.cpp L32180 StopRefusedWalk (clears MotionMaster, StopMoving, rpg idle, -new rpg)
- src/mod_overseer.cpp L32193 DriveTravel, wade-lava block L34508–34594 (MayResumeAfterWade + LegLineCrossesLethalLiquid; hold on dry ground; StopRefusedWalk only when feet dry and no wade issued)
- src/mod_overseer.cpp L9818 OnUpdate ordering: DriveTravel before DriveWadeOutOfLava (L9972)
- src/mod_overseer.cpp L12294 DriveWadeOutOfLava, erases _wadeIssuedAt on first dry feet sample (L12315)
- src/overseer_decisions.cpp L1713 ActiveWadeRepeats, L1729 MayResumeAfterWade, LegLineCrossesLethalLiquid
- tests/test_lava_wade_out.cpp — existing #1834 coverage, passes against current main

## Observation tracing
The #1834 treatment is already present in DriveTravel on pinned pin 45dba463 (which includes 58b8409f). The travel drive's cone-refusal block (StopRefusedWalk + continue, L34451–34504) comes *before* the wade-lava block, so when every forward-bearing is refused, the wade-cap check is skipped that poll. DriveTravel runs before DriveWadeOutOfLava each tick, and DriveWadeOutOfLava drops _wadeIssuedAt the first dry-feet sample, potentially ending wade ownership before the wade movement completes.

The live log: repeated wade-out orders over several minutes at one lava crossing, sustained at a steady repeat; the refusal poll (no walkway corridor in reach) sits inside that stretch, and wade-outs resume on the first polls after the refusal and again near the stretch's close. The log does NOT attribute the return to the travel drive, an unfinished wade-out, another native action, or resumption at another path. No command in the character's bounded ledger across the stretch and the minutes before it.

## Conclusion (source + logs)
The source and logs do not give a reproducible cause for the character's return to lava. The interleaving (briefly dry sample ending wade ownership, then generic refusal interrupting a wade-issued point) is plausible but unproven. No speculative production change is warranted.

## Cheapest missing witness
The movement owner between an exact dry arrival (after a wade-out) and the first wet sample — i.e., what moved the character back into lava, and whether it was the travel drive resuming a lava-crossing leg, an unfinished wade-out movement, or another native action. A per-poll movement-generator attribution (who issued the move that returned the character to lava) is the missing witness.

## Scope to checkpoint
Do not change the generic refusal (it must still stop stale travel-owned motion, incl. layered-ground #1932). Do not lower the test threshold. Keep the legal dry path usable. Leave the live box open for the lead. Do not merge, restart, write realm commands, manually run a decree, or force movement.

## Next step
Trace the missing witness: a per-poll movement-generator attribution between an exact dry arrival (after a wade-out) and the first wet sample, so the return to lava has a named owner. The live acceptance box on #1834 stays open until that witness exists and a roll proves it. Run hosted checks when the adapter toolchain is available; otherwise report the exact outcome and the missing witness.
