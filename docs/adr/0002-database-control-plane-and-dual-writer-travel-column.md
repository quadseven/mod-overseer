# Database-table control plane with dual-writer travel column and schema-drift guards

The outside bridge and `mod-overseer` communicate exclusively through `overseer_*` tables in the `characters` database rather than an in-process RPC or HTTP server, and `overseer_roster.travel_npc` is deliberately shared by both writers. At startup the module probes `INFORMATION_SCHEMA` (`SchemaHasColumns`) and degrades gracefully when a newer table or column has not been migrated yet.

## Considered Options

- **Add an HTTP/gRPC control server inside the worldserver**: rejected because it couples worldserver thread safety, auth, and lifecycle to external clients and breaks offline auditability.
- **Crash on missing migration columns**: rejected because image rolls and SQL migrations can land in either order across realms.

## Consequences

- Because two writers share `travel_npc`, every internal claim and release must pass through Movement Ownership (`src/overseer_movement_ownership.h`) with foreign-aim fencing, synchronous compare-and-swap clears, and a hand-back clock.
- Refusal and strike memory must persist synchronously to `overseer_travel_refusal` (`DatabaseRefusalStore` in `src/mod_overseer.cpp`) so a restart does not walk straight back into a lethal or loop-refused bridge aim.
