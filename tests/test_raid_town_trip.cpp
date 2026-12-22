/*
 * #1789: a bag-room town trip held the raid head for 20 minutes of ASSEMBLE
 * after the run's pre-form bag gate had given up, and the trip's end released
 * the head's door walk. Two decisions stop both:
 *
 *  - RaidRunOwnsTheParty: from ASSEMBLE on the raid run owns its party, so a
 *    town trip neither opens nor goes on (FORM keeps its own bag gate);
 *  - TownTripMayRelease: a trip gives back only an aim it claimed itself, never
 *    a run's, and never one nobody claimed: that one the overseer wrote (#1958).
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>

using namespace OverseerDecisions;

namespace
{
int failures = 0;

void Expect(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}
}  // namespace

int main()
{
    Expect("no run: a town trip may go", !RaidRunOwnsTheParty(RaidRunPhase::Idle));
    Expect("FORM: the run's own bag gate deals with bag room", !RaidRunOwnsTheParty(RaidRunPhase::Form));
    Expect("ASSEMBLE: the head walks to the door, no town trip", RaidRunOwnsTheParty(RaidRunPhase::Assemble));
    Expect("ENTER owns the party", RaidRunOwnsTheParty(RaidRunPhase::Enter));
    Expect("HOLD owns the party", RaidRunOwnsTheParty(RaidRunPhase::Hold));
    Expect("CLEAR owns the party", RaidRunOwnsTheParty(RaidRunPhase::Clear));
    Expect("RECOVER owns the party", RaidRunOwnsTheParty(RaidRunPhase::Recover));

    Expect("the trip's own claim is given back", TownTripMayRelease(true, TravelOwner::TownTrip));
    Expect("an aim nobody claimed is the overseer's (#1958)", !TownTripMayRelease(false, TravelOwner::TownTrip));
    Expect("a run's door walk is left alone when the trip ends", !TownTripMayRelease(true, TravelOwner::Run));
    Expect("a catch-up claim is not the trip's", !TownTripMayRelease(true, TravelOwner::CatchUp));
    Expect("an exit evacuation is not the trip's", !TownTripMayRelease(true, TravelOwner::Exit));

    if (failures)
        return 1;
    std::printf("a raid run past FORM owns its party and a town trip releases only its own aim\n");
    return 0;
}
