# Pure C++17 decisions and header-only deepened modules

Pure decision logic (`src/overseer_decisions.{h,cpp}`) and deepened stateful modules (`src/overseer_<domain>.h`, starting with `src/overseer_movement_ownership.h` and `src/overseer_travel_refusal.h`) must include only the C++ standard library and other pure headers, never AzerothCore or mod-playerbots headers. Each deepened module exposes an explicit adapter seam (production core/SQL adapter in `src/mod_overseer.cpp`, in-memory or scripted adapter in the header) and stays header-only rather than adding a new `.cpp` translation unit.

## Considered Options

- **Compile against AzerothCore in every unit test**: rejected because a full core build takes 36 to 90 minutes and blocks rapid red-green TDD.
- **Add new `.cpp` translation units per extracted module**: rejected for now because the PR adapter gate (`check.adapter.yml`) compiles only `src/mod_overseer.cpp` with `-fsyntax-only`, so a separate `.cpp` file touching core types would go unchecked until the slow post-merge build on `main`.

## Consequences

- `bash scripts/check-locally.sh decisions` compiles and runs every unit test in seconds with `-Wall -Wextra` and no core include path, enforcing isolation at compile time.
- Including every `src/overseer_<domain>.h` from `src/mod_overseer.cpp` guarantees both `decisions` and `adapter` / `adapter (heads)` CI verify it on every PR without changing workflow files.
