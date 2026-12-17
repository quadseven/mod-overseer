/*
 * The wheel stays with the refused walk until ground is proved (mod-overseer
 * ticket 1932).
 *
 * The travel drive's refusal branch stops the walk and takes `new rpg` off on
 * every refused poll, "so if it moves, something else moved it". The something
 * else was measured once: the leadership poll re-granted the strategy to a
 * leader whose walking intent carries it, upstream's own status update turned
 * the idled status into a random destination, and the character walked off
 * ground no bearing had proved and onto the death table within seconds of the
 * first refused poll. The rule this
 * test pins, from that ticket: from the first refused poll until a step is
 * proved or the errand is given up, the character's wheel is held, and a
 * leader standing in an episode must not be re-armed. The give-up ends the
 * episode even when the release it runs is declined by a newer aim - the
 * bound cannot leave the wheel held with nothing left to free it.
 *
 * The numbers below are the ones the refusal itself is logged with: every
 * bearing refused before eight yards of ground could be proved, the errand
 * given up after eight consecutive refused polls. Compiled against
 * src/overseer_decisions.cpp.
 */

#include "overseer_decisions.h"

#include <cstdio>

using namespace OverseerDecisions;

namespace
{
int failures = 0;

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

// One refused poll at the same feet, eight yards of ground asked for, eight
// consecutive polls to the give-up - the shape the refusal log line states.
FootingRefusalVerdict RefusedPoll(FootingRefusalState& state)
{
    return FootingRefused(state, 0u, 100.f, 200.f, 600.f, 8.f, 8.f, 8u);
}
}  // namespace

int main()
{
    {
        // A leader no poll has refused stands where it has always stood: the
        // wheel is free and the standing grant rule applies unchanged.
        FootingRefusalState fresh;
        Check("a fresh record never holds the wheel",
              !FootingRefusalHoldsTheWheel(fresh));
    }
    {
        // The first refused poll anchors the episode. From that poll on, the
        // walk is stopped, the strategy is off and the status is idle - the
        // one state a fresh grant must not interrupt.
        FootingRefusalState state;
        RefusedPoll(state);
        Check("the first refused poll holds the wheel",
              FootingRefusalHoldsTheWheel(state));
    }
    {
        // The episode is anchored to a place, not to a poll: still held while
        // every poll keeps being refused, up to and past the give-up bound.
        FootingRefusalState state;
        for (unsigned poll = 0; poll < 10; ++poll)
            RefusedPoll(state);
        Check("still held while every poll keeps being refused",
              FootingRefusalHoldsTheWheel(state));
    }
    {
        // A poll that proves a step ends the episode - that is the poll the
        // travel drive grants and writes the aim in the same breath - and the
        // wheel is free again.
        FootingRefusalState state;
        RefusedPoll(state);
        RefusedPoll(state);
        FootingHeld(state);
        Check("a proved step frees the wheel", !FootingRefusalHoldsTheWheel(state));
    }
    {
        // Freed and refused again is a new episode at the same feet, and the
        // wheel is held again from its first refused poll.
        FootingRefusalState state;
        RefusedPoll(state);
        FootingHeld(state);
        Check("free between episodes", !FootingRefusalHoldsTheWheel(state));
        RefusedPoll(state);
        Check("a new episode holds the wheel from its first refused poll",
              FootingRefusalHoldsTheWheel(state));
    }
    {
        // THE BOUND DOES NOT LEAVE THE WHEEL HELD. At the give-up poll the
        // drive ends the episode itself - the give-up runs FootingHeld before
        // it releases, because the release can be declined by a newer aim and
        // then no poll of this errand would ever run again to free the wheel.
        // Whatever the release decides, the episode is over at the bound.
        FootingRefusalState state;
        FootingRefusalVerdict verdict;
        for (unsigned poll = 0; poll < 8; ++poll)
            verdict = RefusedPoll(state);
        Check("the bound is the give-up poll", verdict.giveUp);
        Check("still held up to the bound", FootingRefusalHoldsTheWheel(state));
        FootingHeld(state);  // what the drive's give-up block runs
        Check("the give-up frees the wheel",
              !FootingRefusalHoldsTheWheel(state));
    }
    if (failures == 0)
        std::printf("ok\n");
    return failures ? 1 : 0;
}
