# Plan: operator repair thought attribution (mod-overseer#964)

> **Status 2026-12-09:** the sections below predate the lead review of the draft PR (#1862). The completion witness they assume does not exist at the pin, and the smallest core dependency that supplies it is now known and reported. Read **the departure section at the end of this file first**; the "producer contract" fail-closed paragraph and the "Risk" paragraph are corrected there.

Ticket quadseven/mod-overseer#964 has one open box: an operator repair must record a durable intervention thought for the named character, attributed to the intervention and not to the character's own action. Nothing in the module records that today. The retired bridge rows (`overseer_command` kind='gm', free-text source, no authorization marker) are the only historical grant trail, and `DoGmCommand` answers them with the retired refusal, so nothing about that table can feed a durable write.

## The authoritative source was found (2026-12-08)

Read at the pinned core (realm-pins.env: mod-playerbots/azerothcore-wotlk 8a4e76eac8c4ccebf547113afe7b51d6c3e91641), not from memory:

- `src/server/game/Scripting/ScriptDefines/AllCommandScript.h` + `ScriptDefines/AllCommandScript.cpp`: `OnTryExecuteCommand(ChatHandler&, std::string_view cmdStr)` is dispatched from `ChatCommands/ChatCommand.cpp:326`, after the command text is matched and before it executes, on the invoker's thread. Returning true always keeps the hook audit-only: it reads, and vetoes nothing, and grants no permission the core does not already enforce.
- The core's own operator audit agrees this is the operator moment: `ChatCommand.cpp:156` `LogCommandUsage` → `LOG_GM` fires for every command a non-player-security session runs.
- The verb lands the item synchronously on the same thread: `scripts/Commands/cs_misc.cpp:1734` `HandleAddItemCommand` calls `playerTarget->StoreNewItem(...)`, and `Entities/Player/PlayerStorage.cpp:2685` fires `OnPlayerStoreNewItem` inside `Player::StoreNewItem` — the hook this module already carries (the A STORE hook, #572). One call, one hook firing, the item alive.
- The core's default RBAC puts `additem` (permission 488 → linked group 197) under security level 2 (`rbac_default_permissions` secId 2 → permission 193 → `(193,197)`, `(197,488)`) — the same SEC_GAMEMASTER line the module already uses for the camera observer gate (`ObserveGate`). Bots run SEC_PLAYER sessions built by mod-playerbots, so a member's own command can never pass the gate.
- `.additem` is the only command in the pinned core's `scripts/Commands/` that calls `StoreNewItem`; everything else that stores runs in spell or game-object scripts on map threads, which a thread-keyed watch never sees.

## The producer contract, precisely

An intervention record is the PAIRING of two native moments, neither trusted alone:

1. Pre-execution: `OnTryExecuteCommand` sees `additem ...` (the plain verb; `additem set`, resolved by the core the same second-word way, is not watched) from a console or a SEC_GAMEMASTER-or-better session, and notes an in-flight watch on that thread.
2. Post-store, successful only: the existing `OnPlayerStoreNewItem` finds a fresh watch on the same thread, consumes it, and builds the record — operator-authorized because only the watch marks it, completed because the item is in the bags, recipient/entry/count read from the stored item, record id `item:<guid>` naming the exact instance. `OperatorRepairThoughtFor` (already merged on this branch) then answers the thought, and the module writes it through `RecordEvent` into `overseer_event` with kind `operator_intervention`, via `operator`, the invoker in `source`, and the item guid in `item_guid` — the same columns the naturalize audit reads for earned kinds.

Fail-closed at every gap: no operator command → no watch → no write; a watched command that fails (bad id, no room, offline target) stores nothing → the watch expires unused; any store without a fresh same-thread watch (loot, quest, craft, mail, another thread entirely) stays exactly as attributed today; a removal (`additem ... -5`) stores nothing. `RecordEvent`'s roster gate stays: the thought store exists for the roster's characters, as for every other recorded kind. A watch outlives its command by seconds only, so it cannot label a later store.

> **[2026-12-09, superseded in part]** This paragraph claims a failed command's watch "expires unused" and cannot label a later store. The lead review disproved the second half; see the departure section — a failed command's watch lives until the window's edge and an *earned* store on the same thread can consume it. The paragraph stands as the record of what was believed when the draft was built.

## Files, in order

1. src/overseer_decisions.h and src/overseer_decisions.cpp additions beside the existing decision: `OperatorAdditemIsWatched` (the gate: plain additem verb, console or game-master session, second word not "set") and `OperatorGrantStillFresh` (the watch window, `OperatorGrantWatchSeconds`), both pure and core-free so the decisions job compiles them.
2. src/mod_overseer.cpp: an `OverseerCommandScript : AllCommandScript` that notes the watch and always returns true; a thread-keyed in-flight table; `RecordOperatorIntervention` called from the existing `OnPlayerStoreNewItem` after `NoteStoredItem`; registration in `Addmod_overseerScripts`.
3. tests/test_loot_council.cpp: the watch-gate and freshness checks beside `AnOperatorRepairIsAnAttributedIntervention`, plus the composed watch → record → thought path.
4. Unchanged: `DoGmCommand` (the bridge refusal stands), `ParseGmAdditem`, the naturalize audit, every permission, and all SQL — `overseer_event` already carries kind, via, source and item_guid.

## Checks

The C++ compiles in CI only (this pod has no g++), so the decisions job is the first compile of the two decisions files and the build job is the first compile of the module against the pinned core. The Python steps of `scripts/check-locally.sh decisions` run locally before any push.

## Risk

The watch is a reading of who typed a command, not a new power: it adds no permission, vetoes nothing, and the module still grants nothing (`tests/test_natural_only.cpp` must stay green — the new code calls nothing on its grant list). A mislabeled store needs an operator's failed additem and an unrelated bag-creating store on the same session thread inside the watch window, and the session thread runs one handler at a time, so the window is empty in practice. A repair to a character off the roster writes no row — the same gate every other recorded kind lives behind.

> **[2026-12-09, superseded]** The "window is empty in practice" claim is wrong; the departure section shows the world-update thread runs session updates and console commands through the same loop, so the window is reachable by an ordinary quest-reward store.

## Departure (2026-12-09): the pin exposes no command-scoped success witness

The lead review of the draft PR (#1862) found the hole in the producer contract, and the ticket then asked one precise question: is there a native source at the pin that proves completion and matches the exact invocation, recipient and item? Every candidate was read at the pinned SHA named in the ticket (8a4e76eac8c4ccebf547113afe7b51d6c3e91641), and the answer is **no**. Nothing in the files list changes because of this; the store-side half of the contract stands as the second half of the future pairing. What changes is the first half: the completion witness does not exist at this pin, so the dependency that supplies it is named here and reported, not worked around.

### The hole, confirmed at the pin

`OnTryExecuteCommand` is dispatched from `ChatCommandNode::TryExecuteCommand` (`src/server/game/Chat/ChatCommands/ChatCommand.cpp:326`) after matching and **before** the invoker runs; the invocation's bool (`cmd->IsInvokerVisible(handler) && cmd->_invoker(&handler, oldTail)`, line 333) is computed and discarded by the core. Every failure branch of `HandleAddItemCommand` (`src/server/scripts/Commands/cs_misc.cpp:1734` — bad item id, no target, offline target, full bags) returns after the note is taken, so a watched command that fails leaves the note in the thread table until `OperatorGrantWatchSeconds` expires. The review's citations show the window is reachable, disproving the "Risk" paragraph above:

- `World::Update` runs `sWorldSessionMgr->UpdateSessions` (`src/server/game/World/World.cpp:1227`) and later `ProcessCliCommands` (`World.cpp:1350`) on the same world-update thread, one after another.
- The session filter (`src/server/game/Server/WorldSession.cpp:88`, `WorldSessionFilter::Process`) sends thread-unsafe packets — quest handlers among them — through `UpdateSessions`.
- The quest-reward path calls `Player::StoreNewItem` (`src/server/game/Entities/Player/PlayerQuest.cpp:713` and `:736`), which fires `OnPlayerStoreNewItem` (`src/server/game/Entities/Player/PlayerStorage.cpp:2685`) on that same thread.

So an operator's failed `.additem` in one tick and an earned quest-reward store of the same item entry to the same character in the next, on the same thread inside the window, consumes the stale note and writes kind `operator_intervention` for an item no operator granted. The regression the review asked for — a failed invocation followed by an earned store writes nothing — would fail against this branch's code today, which is exactly why it is not shipped red.

### The search, exhaustively

- `src/server/game/Scripting/ScriptDefines/AllCommandScript.h` exposes exactly three hooks: `OnHandleDevCommand`, `OnTryExecuteCommand`, `OnBeforeIsInvokerVisible`. The third fires inside `IsInvokerVisible`, which the matching loop and help rendering also call, and in `TryExecuteCommand` it still sits *before* the invoker in the same boolean expression. No hook observes the invoker's result.
- `CommandScript` registers a module's own commands only, and wrapping `additem` by re-registering it is not a path: the table is built by `ChatCommandNode::LoadFromBuilder` (`ChatCommand.cpp:33`), where a second invoker for the same name trips `ASSERT(!_invoker, "Duplicate blank sub-command.")` at line 37 — a load-time crash, not an override.
- The core's own post-success moment, `LogCommandUsage` (`ChatCommand.cpp:156`), is reached only inside the success branch (line 336) — but it is a file-local static that writes `LOG_GM`; nothing dispatches it to scripts.
- The store moment itself, `OnPlayerStoreNewItem` (`PlayerScript.h:464`, dispatched at `PlayerStorage.cpp:2685`), fires for every earned store in the world with no invocation scope — it is the second half of the pairing, not the witness.
- Nothing adjacent elsewhere: `SessionScript` (one hook, `OnSessionUpdate`), `AllItemScript` (use/accept/remove/expire/gossip), `MailScript`, `GlobalScript`, `ServerScript`, `WorldScript` — none is command-scoped. Upstream master of the core carries the identical three-hook `AllCommandScript`, so the witness does not exist there either.

### The smallest core dependency, named

The missing information — the invocation's return value — is computed by the core at `ChatCommand.cpp:333` and dropped. The smallest dependency is a post-invocation script hook dispatched there, shaped like `OnAfterExecuteCommand(ChatHandler& handler, std::string_view cmdStr, bool success)`: one call site after the invocation branch at lines 332–342, the virtual on `AllCommandScript` (with its registration entry in `AllCommandScript.cpp`), and a `ScriptMgr` wrapper. With it the contract becomes small and sound: the pre-note stands, the store consumes the note during the invocation as now, and the after-hook clears the thread's note at command end whatever the outcome. The window becomes exactly the command; the failed-invocation-then-earned-store regression becomes writable and green; and matching the exact recipient and item rides on the store that landed inside the window.

Its natural homes are this repo's own `patches/azerothcore-wotlk/` (temporary by construction, waiting on an upstream PR) or the upstream PR itself. Neither is built in this slice: the ticket says to report the dependency before scope broadens, and this section is that report.

### What this means for the draft

- The branch keeps its head; the PR stays a draft; the ticket's open box stays open. Nothing merges and no realm write exists in the slice.
- The store-side half (`OperatorAdditemIsWatched`, the thread note, `RecordOperatorIntervention`, the composed-record tests) is kept as written — the dependency does not change it, and it is the second half of the future pairing.
- The review's regression is not shipped failing; it is named here as the first test the core hook unlocks, together with the success-witness test that pairs with it.
- Until the after-hook exists, the producer must be read as known-unsafe rather than fail-closed, and the success-branch comment in `src/mod_overseer.cpp` overstates what the hook can know. Correcting that comment belongs to the slice that lands the dependency, not to this one.

## Departure (2026-12-11): the seam landed on main; this slice wires it and ships the regression

Two things changed after the section above was written, and both point the same way.

1. **The ticket was re-specified.** The refile of quadseven/mod-overseer#964 now reads: "Use the repository's existing pinned-core patch path for the missing lifecycle seam", "Write the existing intervention thought once the command's success and the exact store are both known", "Extend the existing operator-repair test seam for a successful matching store and for a failed command followed by an earned store", and "The existing audit draft owns the producer wiring and durable thought regression after that seam lands." Reported-not-built was the earlier slice's reading; the ticket now directs the build.
2. **The seam landed on main.** quadseven/mod-overseer#1887 added `patches/azerothcore-wotlk/0004-audit-observer-command-seam.patch`: `OnCommandStart(handler, cmdStr)` around the invoker and `OnCommandCompleted(handler, cmdStr, succeeded)` after it, dispatched from `TryExecuteCommand`'s invocation branch. Main carries the seam; no module on main overrides either hook yet.

So this slice builds the wiring the review's changes-requested finding (`hot-path-unguarded`, #1862) demanded - the per-command clear - instead of disabling the producer:

- The note table moves from `src/mod_overseer.cpp` into `overseer_decisions.{h,cpp}` (`OperatorNoteAdditemWatch`, `OperatorTakeAdditemWatch`, `OperatorClearAdditemWatch`): still one note per thread keyed by `std::thread::id`, same window, and now core-free, so `tests/test_loot_council.cpp` can walk the whole lifecycle - success consumes, failed-then-earned takes nothing, the clear is unconditional, a nested command replaces the outer note, and the window remains the ceiling for the one exit the completion does not fire on (a veto after the note, an invoker that never becomes visible).
- `OverseerCommandScript` clears the thread's note in `OnCommandCompleted`, whatever the outcome. The watch window is exactly the command: a failed command's note dies with it, and an earned store is attributed exactly as before.
- `OperatorGrantWatchSeconds` stays as the backstop behind the clear, not the thing that ends a note.

The comments the departure above said belonged to the slice that lands the dependency are corrected in the same slice: the pairing comment in `src/mod_overseer.cpp` and the window comment in `src/overseer_decisions.h` now state the clear-at-completion mechanism instead of the false note-dies-at-the-window's-edge claim the Elder flagged (`doc-code-claim-drift`, #1862). The regression the review asked for - a failed invocation followed by an earned store writes nothing - is the second scenario of `AWatchLivesOnlyWithinItsCommand`, and it is green.
