# Plan: operator repair thought attribution (mod-overseer#964)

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

## Files, in order

1. src/overseer_decisions.h and src/overseer_decisions.cpp additions beside the existing decision: `OperatorAdditemIsWatched` (the gate: plain additem verb, console or game-master session, second word not "set") and `OperatorGrantStillFresh` (the watch window, `OperatorGrantWatchSeconds`), both pure and core-free so the decisions job compiles them.
2. src/mod_overseer.cpp: an `OverseerCommandScript : AllCommandScript` that notes the watch and always returns true; a thread-keyed in-flight table; `RecordOperatorIntervention` called from the existing `OnPlayerStoreNewItem` after `NoteStoredItem`; registration in `Addmod_overseerScripts`.
3. tests/test_loot_council.cpp: the watch-gate and freshness checks beside `AnOperatorRepairIsAnAttributedIntervention`, plus the composed watch → record → thought path.
4. Unchanged: `DoGmCommand` (the bridge refusal stands), `ParseGmAdditem`, the naturalize audit, every permission, and all SQL — `overseer_event` already carries kind, via, source and item_guid.

## Checks

The C++ compiles in CI only (this pod has no g++), so the decisions job is the first compile of the two decisions files and the build job is the first compile of the module against the pinned core. The Python steps of `scripts/check-locally.sh decisions` run locally before any push.

## Risk

The watch is a reading of who typed a command, not a new power: it adds no permission, vetoes nothing, and the module still grants nothing (`tests/test_natural_only.cpp` must stay green — the new code calls nothing on its grant list). A mislabeled store needs an operator's failed additem and an unrelated bag-creating store on the same session thread inside the watch window, and the session thread runs one handler at a time, so the window is empty in practice. A repair to a character off the roster writes no row — the same gate every other recorded kind lives behind.
