/*
 * A refused walk keeps `new rpg` off the leader until ground is proved
 * (mod-overseer ticket 1932).
 *
 * The travel drive stops a refused walk and takes `new rpg` off. The leadership
 * poll used to hand it straight back, and an idle character that carries it is
 * sent to a random place by upstream. The rule pinned here: from the first
 * refused poll the wheel is held, until a step is proved or the errand is given
 * up. FootingRefused decides the give-up, so the bound is checked against its
 * verdict and nothing in this file ends the episode at the bound by hand.
 *
 * LIMIT is TRAVEL_GROUND_REFUSAL_LIMIT in src/mod_overseer.cpp: the errand is
 * given up at the eighth refused poll in a row. Compiled against
 * src/overseer_decisions.cpp.
 */

#include "overseer_decisions.h"

#include <cstdio>

using namespace OverseerDecisions;

namespace
{
constexpr unsigned LIMIT = 8;
int failures = 0;

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

// One refused poll at the same feet, 600 yards from the aim.
FootingRefusalVerdict RefusedPoll(FootingRefusalState& state, unsigned limit = LIMIT)
{
    return FootingRefused(state, 0u, 100.f, 200.f, 600.f, 10.f, 8.f, limit);
}
}  // namespace

int main()
{
    {
        FootingRefusalState fresh;
        Check("a character nothing has refused is not held",
              !FootingRefusalHoldsTheWheel(fresh, LIMIT));
    }
    {
        // Polls 1 to 7 are refused and hold. Poll 8 gives the errand up and
        // lets go, and so does every refused poll after it: a release that was
        // declined for a newer aim leaves the count where it is.
        FootingRefusalState state;
        for (unsigned poll = 1; poll <= 7; ++poll)
        {
            Check("a poll before the bound does not give up", !RefusedPoll(state).giveUp);
            Check("a poll before the bound holds the wheel",
                  FootingRefusalHoldsTheWheel(state, LIMIT));
        }
        Check("the eighth refused poll gives up", RefusedPoll(state).giveUp);
        Check("the give-up lets go of the wheel", !FootingRefusalHoldsTheWheel(state, LIMIT));
        Check("the ninth refused poll still gives up", RefusedPoll(state).giveUp);
        Check("the wheel stays free after the give-up",
              !FootingRefusalHoldsTheWheel(state, LIMIT));
    }
    {
        // FootingHeld is what the travel drive runs on a poll that proved a step.
        FootingRefusalState state;
        RefusedPoll(state);
        RefusedPoll(state);
        FootingHeld(state);
        Check("a proved step lets go of the wheel", !FootingRefusalHoldsTheWheel(state, LIMIT));
        RefusedPoll(state);
        Check("a new refusal holds it again", FootingRefusalHoldsTheWheel(state, LIMIT));
    }
    {
        // A zero limit never gives up, as FootingRefused documents.
        FootingRefusalState state;
        bool gaveUp = false;
        for (unsigned poll = 0; poll < 20; ++poll)
            gaveUp = RefusedPoll(state, 0u).giveUp || gaveUp;
        Check("a zero limit never gives up", !gaveUp);
        Check("a zero limit holds for as long as it is refused",
              FootingRefusalHoldsTheWheel(state, 0u));
    }
    if (failures == 0)
        std::printf("ok\n");
    return failures ? 1 : 0;
}
