# report — mod-overseer#1834 (Utta lava wade-out loop)

## Claim
claim:lead-wow on quadseven/mod-overseer issue 1834.

## Source examined
- src/mod_overseer.cpp L32180 StopRefusedWalk (clears MotionMaster, StopMoving, rpg idle, -new rpg)
- src/mod_overseer.cpp L32193 DriveTravel, wade-lava block L34508–34594 (MayResumeAfterWade + LegLineCrossesLethalLiquid; hold on dry ground; StopRefusedWalk only when feet dry and no wade issued)
- src/mod_overseer.cpp L9818 OnUpdate ordering: DriveTravel before DriveWadeOutOfLava (L9972)
- src/mod_overseer.cpp L12294 DriveWadeOutOfLava, erases _wadeIssuedAt on first dry feet sample (L12315)
- src/overseer_decisions.cpp L1713 ActiveWadeRepeats, L1729 MayResumeAfterWade, LegLineCrossesLethalLiquid
- tests/test_lava_wade_out.cpp — existing #1834 coverage, passes against current main

## Observation tracing
The #1834 treatment is already present in DriveTravel on pinned pin 45dba463 (which includes 58b8409f). The travel drive's cone-refusal block (StopRefusedWalk + continue, L34451–34504) comes *before* the wade-lava block, so when every forward-bearing is refused, the wade-cap check is skipped that poll. DriveTravel runs before DriveWadeOutOfLava each tick, and DriveWadeOutOfLava drops _wadeIssuedAt the first dry-feet sample, potentially ending wade ownership before the wade movement completes.

The live log: 65 wade-out orders 04:30:09–04:42:46, 49 in a 9m44s window at map 0 near (-7590,-830,194); repeat 3 sustained; route refusal at 04:41:45 (no Lothos walkway corridor); wade-outs again at 04:41:47, 04:42:36, 04:42:46. The log does NOT attribute the return to the travel drive, an unfinished wade-out, another native action, or resumption at another path. No command in the bounded Utta ledger read 04:25 onward.

## Conclusion (source + logs)
The source and logs do not give a reproducible cause for Utta's return to lava. The interleaving (briefly dry sample ending wade ownership, then generic refusal interrupting a wade-issued point) is plausible but unproven. No speculative production change is warranted.

## Cheapest missing witness
The movement owner between an exact dry arrival (after a wade-out) and the first wet sample — i.e., what moved Utta back into lava, and whether it was the travel drive resuming a lava-crossing leg, an unfinished wade-out movement, or another native action. A per-poll movement-generator attribution (who issued the move that returned the character to lava) is the missing witness.

## Scope to checkpoint
Do not change the generic refusal (it must still stop stale travel-owned motion, incl. layered-ground #1932). Do not lower the test threshold. Keep the legal dry path usable. Leave the live box open for the lead. Do not merge, restart, write realm commands, manually run a decree, or force movement.

## Next step
Open a same-claim draft PR carrying an empty commit with ## Plan (files, order, tests, riskiest step). Preserve and refresh it on plan changes. Run hosted checks when the adapter toolchain is available; otherwise report the exact outcome and the missing witness.
