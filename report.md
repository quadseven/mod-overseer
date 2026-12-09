# Report: mod-overseer#1880 audit observer seam - tests-only follow-up

## Status
In progress — draft PR to be opened, tests to be written.

## Context
- Patch PR #1887 is merged at 3b03f07 (Add audit observer command seam through core patch mechanism).
- Issue #1880 still open; first two acceptance boxes need a synthetic observer test.
- Patch PR left the adapter consumer test out of scope; only the real adapter consumer was excluded.
- Now writing tests-only follow-up on fresh branch from merged main.

## Acceptance boxes to satisfy
1. Synthetic observer sees a matched command start at actual invocation and one completion with the real success or failure result.
2. Refused/unmatched command leaves no observation active; failed command followed by second invocation carries no state into that invocation.
3. Pinned core accepts the patch; adapter check exercises the event interface with no consumer installed.
4. Patch documents the observer contract (already done in patch header).

## Plan
### Files
1. `tests/test_audit_observer_seam.cpp` — C++ test that exercises the actual pinned patch seam:
   - Synthetic AllCommandScript observer that records OnCommandStart/OnCommandCompleted calls
   - Verifies start+completion on successful invocation
   - Verifies start+completion with failure result on failed invocation
   - Verifies no hooks fire for refused/unmatched commands
   - Verifies no state carries into a second invocation after a failure
2. `scripts/check-locally.sh` — wire the test into run_decisions (compile-only, no core include path needed if test uses only overseer_decisions + synthetic stub) OR run_adapter (full pinned core tree).
3. `report.md` — update with results.

### Order
1. Open draft PR with ## Plan
2. Write the test file
3. Wire it into the appropriate check function
4. Run the check locally
5. Verify patch applicability against extracted pinned tree
6. Open/update PR

### Riskiest step
Compiling the test against the patched core headers — the core's ScriptMgr.h has many dependencies. May need to stub or use the adapter check's full tree layout.

## Environment note
Extracted pinned core tree available at /tmp/acore-extract/ for reference and compile testing.
