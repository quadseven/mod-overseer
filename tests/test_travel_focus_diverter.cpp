/*
 * A DIVERTER THAT COMES BACK MID-ERRAND IS TAKEN OFF AGAIN (mod-overseer#1534).
 *
 * The travel focus records what it stood down so it can give back exactly that. It
 * read a recorded strategy as absent and never asked the engine, so one that came
 * back when upstream rebuilt the character's strategies stayed on for the whole trip.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>

using namespace OverseerDecisions;

int main()
{
    int failures = 0;
    auto const check = [&](char const* what, DiverterStep got, DiverterStep want)
    {
        if (got == want)
            return;
        std::printf("FAIL %s\n", what);
        ++failures;
    };
    // (on record as taken, on the engine now)
    check("setting off: taken and recorded", TravelDiverterStep(false, true),
          DiverterStep::TakeAndRecord);
    check("never carried: left", TravelDiverterStep(false, false), DiverterStep::Leave);
    check("taken and still off: left", TravelDiverterStep(true, false), DiverterStep::Leave);
    check("taken and back on: taken again, not recorded twice", TravelDiverterStep(true, true),
          DiverterStep::TakeAgain);
    if (failures)
        std::printf("travel focus diverter: %d failures\n", failures);
    else
        std::printf("travel focus diverter: ok\n");
    return failures ? 1 : 0;
}
