# Bridge owns cross-character policy; module owns in-world execution and safety bounds

Cross-character policy (inventory disposition, auction pricing, raid lineup assignment, and cross-session death-loop detection) lives in the outside bridge, while `mod-overseer` owns real-time in-world execution, physical safety circuit breakers (lethal travel refusal, poison-aim clearing, fruitless-bags suppression, hidden-plane detection), and deterministic offline fallbacks (such as the loot-council heuristic).

## Considered Options

- **Duplicate economic disposition and raid lineup logic inside C++**: rejected because compiled copies silently drift from the bridge's rules and require a slow worldserver image rebuild for every policy tweak.
- **Move all real-time safety checks into the bridge**: rejected because bridge polling latency is too coarse to stop death loops, magma re-entry, or unresolvable travel aims before repeated wipes occur.

## Consequences

- The module never hard-codes deployment-specific guilds, characters, or vendor disposition tables; every realm-specific choice arrives through configuration or database rows.
- Every external dependency has a bounded dwell or fallback (`LootCouncilHeuristic`, `FruitlessBagsMark`, `TravelRefusalBook`) so a slow or offline bridge cannot wedge characters indefinitely.
