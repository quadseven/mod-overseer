# Zero-fuzz build-time patches and C++20 requires compatibility seam

Small hooks and APIs missing from pinned AzerothCore or mod-playerbots (such as `SendCastResult` and aimed wander NPCs) are maintained as zero-fuzz patch files in `patches/` applied by `apply-patches.sh`, while API differences between the pinned core SHA and upcoming upstream heads are absorbed by template-dependent C++20 `if constexpr (requires { ... })` checks in `src/overseer_core_compat.h` (the core builds with C++20).

## Considered Options

- **Maintain a full private fork of AzerothCore and mod-playerbots for overseer hooks**: rejected because carrying a long-lived core fork creates heavy rebase friction on every upstream update.
- **Target only the current pin and fix breakages during rolls**: rejected because upstream API changes would block every realm roll unexpectedly.

## Consequences

- `realm-pins.env` is the single source of truth for both current pins and next-roll upstream heads, and PR CI runs both `adapter` and `adapter (heads)` so breakages surface before a roll begins.
- Zero-fuzz application (`apply-patches.sh`) guarantees a silently misapplied patch fails the build immediately instead of misbehaving at runtime.
