/*
 * A member split from its leader is gathered, not left at the foot limit or
 * handed the solo roam (#1907).
 *
 * Measured on the dev realm on 2026-12-11: a leader went back for a member
 * stranded across a choke, the fetch ended at the foot limit ("it is 827 yards
 * away ... it walks the rest"), the member's walk stalled, and the next fetch
 * ended at the foot limit again (1,207 yards). Another member about 2,000
 * yards from the same leader was granted the solo roam, so the family neither
 * waited for it nor went back for it.
 *
 *  - A REPEAT FETCH GATHERS. A held member whose last fetch ended at the foot
 *    limit, and that has not been read inside the gathered line since, is
 *    fetched to the gathered line: ReadFetch does not answer Arrived at the
 *    foot limit for it. A first fetch for a held member still ends at the foot
 *    limit, and an unheld member is gathered as before.
 *  - NO ROAM WHILE SPLIT. IndividualRoamRefusal refuses the grant to a member
 *    past the gathered line from its leader on the same map, takes a held
 *    grant back past the foot limit, and still grants one inside the line.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdlib>
#include <iostream>
#include <string>

using namespace OverseerDecisions;

namespace
{
int failures = 0;

void Check(bool ok, char const* what)
{
    if (!ok)
    {
        std::cerr << "FAIL " << what << "\n";
        ++failures;
    }
}

// CATCH_UP_FOOT_LIMIT_YARDS, FOLLOW_CATCH_UP_YARDS, FETCH_CEILING_SECONDS and
// FOLLOW_CATCH_UP_DONE_YARDS, as mod_overseer.cpp sets them.
constexpr FetchLimits FETCH{1500.f, 500.f, 20 * 60, 100.f};

FetchFacts Fetching(float yards, bool needsGathering)
{
    FetchFacts facts;
    facts.leaderFree = true;
    facts.targetFetchable = true;
    facts.targetYards = yards;
    facts.fetchingForSeconds = 60;
    facts.targetNeedsGathering = needsGathering;
    return facts;
}

// A level 60 follower of an unlinked family, no errand, in a zone its band
// admits, on its leader's map at `yards`.
IndividualRoamFacts Roaming(float yards, bool holdsGrant)
{
    IndividualRoamFacts facts;
    facts.enabled = true;
    facts.familyLinked = false;
    facts.zoneHasBand = true;
    facts.zoneBandTop = 57;
    facts.level = 60;
    facts.now = 100000;
    facts.leaderYards = yards;
    facts.holdsGrant = holdsGrant;
    facts.grantYards = 500.f;
    facts.keepYards = 1500.f;
    return facts;
}
}  // namespace

int main()
{
    // --- a repeat fetch gathers ------------------------------------------------
    Check(!FetchNeedsGathering(true, false),
          "a first fetch for a held member still ends at the foot limit");
    Check(FetchNeedsGathering(false, false), "an unheld member is gathered, as before");
    Check(FetchNeedsGathering(true, true),
          "a held member whose last fetch ended at the foot limit is gathered");
    {
        // The first fetch, 14:34:41 to 14:36:11: the leader reaches 827 yards
        // and the hold lifts there.
        FetchFacts const first = Fetching(827.f, FetchNeedsGathering(true, false));
        Check(ReadFetch(first, FETCH) == FetchStep::Arrived,
              "the first fetch arrives at the foot limit");
        // The second, 15:09:45 to 15:10:45, ended at 1,207 yards. It is a
        // repeat, so it goes on to the gathered line.
        FetchFacts again = Fetching(1207.f, FetchNeedsGathering(true, true));
        Check(again.targetNeedsGathering, "the repeat reads targetNeedsGathering");
        Check(ReadFetch(again, FETCH) == FetchStep::Continue,
              "the repeat does not arrive at the foot limit");
        again.targetYards = 827.f;
        Check(ReadFetch(again, FETCH) == FetchStep::Continue,
              "nor at the yards the first one stopped at");
        again.targetYards = 500.f;
        Check(ReadFetch(again, FETCH) == FetchStep::Arrived,
              "it arrives at the gathered line");
        again.targetYards = 1207.f;
        again.fetchingForSeconds = FETCH.ceilingSeconds;
        Check(ReadFetch(again, FETCH) == FetchStep::GiveUp,
              "and is still bounded by the fetch ceiling");
    }

    // --- no roam while split ---------------------------------------------------
    Check(IndividualRoamRefusal(Roaming(100.f, false)) == RoamRefusal::None,
          "a member beside its leader is granted the roam");
    Check(IndividualRoamRefusal(Roaming(500.f, false)) == RoamRefusal::None,
          "and one on the gathered line");
    Check(IndividualRoamRefusal(Roaming(2000.f, false)) == RoamRefusal::FarFromLeader,
          "a member 2,000 yards from its leader is refused the roam");
    Check(IndividualRoamRefusal(Roaming(800.f, false)) == RoamRefusal::FarFromLeader,
          "a member past the gathered line is not granted it");
    Check(IndividualRoamRefusal(Roaming(800.f, true)) == RoamRefusal::None,
          "a roamer that wanders past the gathered line keeps its grant");
    Check(IndividualRoamRefusal(Roaming(1501.f, true)) == RoamRefusal::FarFromLeader,
          "and loses it past the foot limit, so it follows and can be fetched");
    Check(IndividualRoamStep(true, IndividualRoams(Roaming(2000.f, true))) == RoamStep::TakeBack,
          "a held grant past the foot limit is taken back");
    Check(IndividualRoamRefusal(Roaming(-1.f, false)) == RoamRefusal::None,
          "an unread leader changes nothing");
    {
        IndividualRoamFacts const nothingKnown;
        Check(nothingKnown.leaderYards < 0.f, "the default reads as an unread leader");
    }
    {
        IndividualRoamFacts f = Roaming(2000.f, false);
        f.apartFromLeader = true;
        Check(IndividualRoamRefusal(f) == RoamRefusal::OtherMap,
              "another map is still named first");
    }
    Check(RoamRefusalIsSaid(RoamRefusal::FarFromLeader), "the refusal is said once when it changes");
    Check(std::string(RoamRefusalName(RoamRefusal::FarFromLeader)) == "too far from its leader",
          "and reads as what it is");

    if (failures)
    {
        std::cerr << failures << " failure(s)\n";
        return EXIT_FAILURE;
    }
    std::cout << "test_split_member_regroups: ok\n";
    return EXIT_SUCCESS;
}
