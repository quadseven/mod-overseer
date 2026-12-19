# Group run is two lifecycles over one clear supervision

Status: accepted, 2026-12-19 (#1315, under the module deepening epic #1311).

## Context

#1315 asked whether the family dungeon run and the guild finder run are one shape: a single Group Run module that takes the family and the guild as two adapters. The ticket made the comparison a spike and named "no" a valid result, so nothing was built before it. This record is that comparison, read from `src/mod_overseer.cpp`, `src/overseer_decisions.h` and `src/overseer_decisions.cpp` on main.

## What each run is

| Concern | Family run | Guild finder run |
|---|---|---|
| State | `DungeonRunCoordinatorState`, ten `DungeonRunPhase` values (Idle, Resetting, Gathering, Barrier, Enter, StagedInside, Clearing, Exiting, Repairing, Recovering) | `GuildRun`, three `GuildRunPhase` values (Queue, Inside, Leaving) |
| Members | roster rows of one family, a leader, one run per campaign | five seats (`GuildSeat`: tank, healer, three damage), picked per request, some lent from families (`lent`, `LendBoundDue`) |
| Entry | the party walks to a staging point, a barrier waits for the roster, then all cross the door together | the dungeon finder takes the queued group in; this module moves nobody |
| Group owner | this module's coordinator | the finder, which also saves the group |
| End | `DungeonRunExitOutcome`, then Exiting walks the party out, Repairing, then the next run of the campaign | `GuildRunVerdict` (Running, Cleared, Wiped, Abandoned, TimedOut, Stalled), then Leaving takes the living out and the group is disbanded |
| Death | a lost member is a failed attempt: `RunRecovery` picks a campaign-level recovery (reset, hearth regroup, summon, finder) | a wipe is a corpse run inside the run: `GuildRunRecoveryNext`, `GUILD_RUN_RECOVERY_SECONDS`, `GUILD_RUN_WIPE_LIMIT` |
| Restart | coordinator memory is lost; `DungeonRunAdoptAt` re-enters it from the active `overseer_dungeon_run` row | the row names the group; `GuildRunAdoptNext` and `GuildRunFinderRestoreFacts` give the finder group its dungeon back before any login |
| Tests | `test_dungeon_*`, `test_stopped_run_rearm.cpp`, `test_run_recovery.cpp` | fourteen `test_guild_run_*.cpp` binaries, and `GuildRunNext(GuildRunPoll)` is one pure verdict per poll |

Every row above differs in shape, not only in value. Entry by door versus by finder decides who may move a member, so a shared phase machine would have to carry both "this module walks them" and "this module must not touch them". The finder group persists across a restart and the coordinator's memory does not, so a shared restart rule would be two rules behind one name. The ticket's own risk note is borne out: a false merge could stop natural guild members mid-dungeon or disband a live group.

## What is the same

Both runs supervise the same thing: the dungeon module (`dc on`, `dc ensure`, `dc skip`) that clears the dungeon once the party is inside. The questions they ask of it are the same questions, and so are the answers that have been found by measuring:

- What a module stop means: cleared, resumable (wipe, death, corpse run), a party wait to arm again, or a stop to end on. Shared already in `DungeonModuleStopIsCleared`, `DungeonModuleStopProvesComplete` and `DungeonClearWaitStopRearms`; the guild side wraps them in `GuildRunArmAfterModuleStop`.
- Whether the instance mask contradicts "All bosses cleared!": `DungeonCompletion`, `DungeonRunExpectedMask` and `GuildRunExpectedMask`.
- When to ask the module to be on again: the family re-arms inline in the adapter; the guild has `GuildRunRearmNext` with its own `dc ensure` cooldown.
- When a clearing party counts as stalled and what to do: skip a bounded number of times, then end. The family ladder is inline in `mod_overseer.cpp` (`DUNGEON_CLEAR_STALL_SECONDS` 5 minutes, `DUNGEON_CLEAR_BUSY_CEILING_SECONDS` 15 minutes, `DUNGEON_CLEAR_STALL_YARDS`, `DUNGEON_CLEAR_SKIPS` 3, `DUNGEON_CLEAR_WAIT_REARMS` 3). The guild ladder is a pure decision (`GuildRunStallNext`) whose constants copy the family's by comment: `GUILD_RUN_STALL_SECONDS` 5 minutes ("the family watchdog's own window"), `GUILD_RUN_STALL_BUSY_SECONDS` 15 minutes, `GUILD_RUN_STALL_YARDS` 30 ("the same thirty the family's CLEARING ratchet uses"), `GUILD_RUN_WAIT_REARMS` 3. The copies have already diverged once: `GUILD_RUN_MAX_SKIPS` is 2 and `DUNGEON_CLEAR_SKIPS` is 3, and the comments read record no reason for it.

## Evidence of drift

The same defect has been found and fixed in the family run first and in the guild run later, each time as its own ticket:

- A run whose module stopped on "All bosses cleared!" was booked stalled: family #1328, guild #1331.
- The same stop ending a Blackrock Depths run complete with the Emperor alive, as the mask showed: family #1514, guild #1587.
- The re-arm after a module stop: the guild's version looped to the cap (#1205) until it took the family coordinator's party-wait budget (#1308, `GUILD_RUN_WAIT_REARMS`).
- The CLEARING stall ladder: the family had one, the guild had none until #1086, after runs held their members to the ceiling.
- The guild side landed its own re-arm while survivors remain (#791), role-absence retreat (#808) and encounter-credit clear (#790); the family side was not read for a counterpart to each, and the first step of the follow-up checks that.

## Decision

1. **Do not build one Group Run module over the two lifecycles.** The comparison shows they are alike only where they supervise the dungeon module. Entry, membership, ownership, death handling and restart differ in kind, and the risk named on the ticket (a false merge stopping live guild members) is real. The family and guild keep their own lifecycles.
2. **The guild run needs no new steppable module.** `GuildRunNext` already turns one `GuildRunPoll` into one `GuildRunVerdict`, with fourteen decisions test binaries and the stall, re-arm, recovery, adopt and tactics rules as pure functions. What the guild run lacks is not a module of its own but a shared one for what it copies.
3. **The shared part is a seam: clear supervision.** One module takes a reading of the dungeon module (its stop reason, whether it is armed, the tank's movement, combat and boss credit, the instance mask) and returns one of: nothing, arm again, skip, end complete, end stalled with a reason. The family's CLEARING ladder and the guild's `GuildRunStallNext`, `GuildRunRearmNext` and `GuildRunArmAfterModuleStop` become the two callers, each supplying the facts only its own run can read (the family's roster, the guild's seats). This is a candidate in its own right and is filed as its own ticket; it is not part of this decision's change.
4. **Until that ticket lands, a fix to either ladder names the other side.** A PR that changes a stall, re-arm or module-stop rule on one side says in its body whether the other side needs the same change, and why not if it does not.

## Consequences

- The epic's fourth candidate closes as "keep apart, share the supervision" and the work that remains is smaller and safer than a Group Run module: no lifecycle changes and no new ownership of a finder group.
- The first step of the follow-up is a characterization test that pins the two ladders against the same readings and records where they differ today (the skip count above), so a deliberate difference is separated from drift before any code moves.
- Nothing in this change alters behavior: the ADR adds no code and no test.
