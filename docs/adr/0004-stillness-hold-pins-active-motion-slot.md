# Stillness holds pin MOTION_SLOT_ACTIVE instead of clearing MotionMaster

A stillness hold roots a character by adding `+stay`, removing conflicting autonomous strategies (`-follow`, `-new rpg`, optional `-mount`), calling `StopMoving()`, and pinning `MOTION_SLOT_ACTIVE` with a self-positioned `MovePoint` rather than calling `MotionMaster::Clear()`.

## Considered Options

- **Call `MotionMaster::Clear()` to stop a held character**: rejected because clearing the full motion stack cancels active travel errands, drops flight-path taxis mid-air, and breaks upstream movement generators that expect their slots to remain intact.
- **Rely solely on `+stay` strategy**: rejected because `FollowMovementGenerator` and residual active splines keep dragging followers away from doors, counters, and summon stones between AI ticks.

## Consequences

- `KeepHeldCharactersStill` must re-pin characters that drift on subsequent ticks while explicitly exempting characters in flight, on boats, in combat, or standing in lethal liquid.
- Strategy debt (`addedStay`, `removedFollow`, `removedNewRpg`, `removedMount`) must be tracked and restored accurately even when a new verb supersedes an expired but uncollected hold.
