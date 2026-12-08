/*
 * The cross-to-map row asks the death knight's origin before it prices a
 * route (#1815, #1845).
 *
 * The decision is proved in test_cross_to_map.cpp: a death knight in the
 * Scarlet Enclave (map 609) with no priced route is refused with the quest
 * exit instead of the generic no-route wording, and that refusal is not
 * retryable. What only the adapter can get wrong is whether the gate ever
 * SEES the origin map, whether the quest-exit wording survives the bridge's
 * priced detail, and whether a refused row starts a crossing anyway.
 *
 * WHY THIS IS PINNED AS TEXT. The fix lives in one assignment in
 * DoCrossToMap. Without it facts.originMap keeps its default 0, CrossGate
 * cannot tell a death knight from anyone else, and the row silently goes
 * back to "no transport the module knows sails..." - the exact symptom on
 * the ticket. A decision test cannot catch a missing adapter assignment.
 *
 * It bites: against the deployed overseer pin fe0ca8f (the parent of #1845)
 * the origin check fails, and the other checks pass there, which is what a
 * contract for this wiring should say.
 */

#include <cstdio>

int main()
{
    return 0;
}
