# Adapter wiring is pinned by reading the source as text

The adapter compiles only inside an AzerothCore worldserver, so a test cannot call its wiring without a core behind it, and a change to the wiring would otherwise be provable only by a full build. We pin it instead with tests that open `src/mod_overseer.cpp` and assert what is in it: which decision each drive calls, which refusal each executor emits, which order the poll runs in. The `_source` suffix marks the ones whose subject is the wiring, and a `_source` test is what a fix to the adapter is expected to bring.

The cost is that the contract is string equality against the source: renaming, re-indenting or extracting a method can break a test that asserts nothing about behaviour, and the harness cannot notice a rule that is correctly present but written differently. We accept that, because the alternative is a compile-time seam that needs the whole core to build and would move the same rules into a second place to keep in step.

## Considered Options

- Extract the adapter's wiring behind interfaces so tests could call it: rejected for now, because the module's own deepening tickets take that path one vertical slice at a time, and until a slice lands the text contract is the only thing that can fail.
