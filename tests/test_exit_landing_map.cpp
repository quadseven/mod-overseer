/*
 * Which map a member comes out on when it leaves a dungeon, and so which map
 * its hearthstone's bind is measured against.
 *
 * Pure: compiles against overseer_decisions alone.
 *
 * THE READING. 2026-12-23, Dire Maul East, whose door leads to map 1. The
 * family had gone in by the dungeon finder. At 01:28:58 to 01:29:02 three
 * members went out through the door and came out on map 0, because the core
 * sends a finder group's member back to its own entry point. At 01:34:10 the
 * two left inside, both bound on map 0, were refused their stones because they
 * were "not on map 1 where the exit door lets out".
 */

#include "overseer_decisions.h"

#include <cstdint>
#include <cstdio>
#include <string>

using OverseerDecisions::ExitComesOutOnMap;
using OverseerDecisions::ExitFailureHearthStep;
using OverseerDecisions::ExitHearthFacts;
using OverseerDecisions::ExitHearthImpossibleReason;
using OverseerDecisions::ExitHearthStep;
using OverseerDecisions::ExitLandingFacts;
using OverseerDecisions::ExitLandingMap;
using OverseerDecisions::ExitLandingMapFor;
using OverseerDecisions::OffContinentHearthLetThrough;
using OverseerDecisions::SEALED_WALK_HEARTH_AFTER_SECONDS;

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

// Inside a dungeon in a finder group that took the member in on map 0.
ExitLandingFacts FinderMember()
{
    ExitLandingFacts facts;
    facts.inFinderGroup = true;
    facts.inDungeon = true;
    facts.entryPointKnown = true;
    facts.entryPointMapId = 0;
    facts.bindMapId = 530;
    return facts;
}

// Left inside with a ready stone, at a door that leads to map 1.
ExitHearthFacts Inside(std::uint32_t bindMap)
{
    ExitHearthFacts facts;
    facts.inWorld = true;
    facts.onInsideMap = true;
    facts.alive = true;
    facts.carriesStone = true;
    facts.doorMapKnown = true;
    facts.doorMapId = 1;
    facts.bindMapId = bindMap;
    return facts;
}

ExitHearthFacts InsideByFinder(std::uint32_t bindMap, std::uint32_t entryMap)
{
    ExitHearthFacts facts = Inside(bindMap);
    facts.ownLandingKnown = true;
    facts.ownLandingMapId = entryMap;
    return facts;
}

void TheCoreDecidesWhereAMemberComesOut()
{
    ExitLandingMap const entry = ExitLandingMapFor(FinderMember());
    Check("a finder member comes out at its entry point", entry.known && entry.mapId == 0);

    ExitLandingFacts noEntry = FinderMember();
    noEntry.entryPointKnown = false;
    noEntry.entryPointMapId = 0xFFFFFFFF;
    ExitLandingMap const bind = ExitLandingMapFor(noEntry);
    Check("without an entry point it comes out at its bind", bind.known && bind.mapId == 530);

    ExitLandingFacts noFinder = FinderMember();
    noFinder.inFinderGroup = false;
    Check("outside a finder group the door decides, whatever entry point is left over",
          !ExitLandingMapFor(noFinder).known);

    ExitLandingFacts outside = FinderMember();
    outside.inDungeon = false;
    Check("a member that stands in no dungeon goes by the door",
          !ExitLandingMapFor(outside).known);

    Check("nothing read is the door", !ExitLandingMapFor(ExitLandingFacts{}).known);
}

void TheStoneIsMeasuredAgainstThatMap()
{
    ExitHearthFacts const measured = InsideByFinder(0, 0);
    Check("the map it comes out on is its own", ExitComesOutOnMap(measured) == 0);
    Check("the reading of 2026-12-23: the stone is cast",
          ExitFailureHearthStep(measured) == ExitHearthStep::Cast);
    Check("and nothing is impossible about it", ExitHearthImpossibleReason(measured).empty());

    ExitHearthFacts const byDoor = Inside(0);
    Check("without an own map the door's counts", ExitComesOutOnMap(byDoor) == 1);
    Check("and the stone is withheld as before",
          ExitFailureHearthStep(byDoor) == ExitHearthStep::Impossible);
    Check("in the words it had before",
          ExitHearthImpossibleReason(byDoor) ==
              "hearthstone bound on map 0, not on map 1 where the exit door lets out, so "
              "the stone is withheld and the member is held for the walk out (#1388)");
}

void ABindOnTheDoorsMapIsWithheldWhenTheOthersComeOutElsewhere()
{
    ExitHearthFacts const stricter = InsideByFinder(1, 0);
    Check("a stone bound where only the door leads is withheld",
          ExitFailureHearthStep(stricter) == ExitHearthStep::Impossible);
    Check("and the reason names the map the member comes out on",
          ExitHearthImpossibleReason(stricter) ==
              "hearthstone bound on map 1, not on map 0 where the dungeon finder puts this "
              "member back, so the stone is withheld and the member is held for the walk "
              "out (#1388)");

    ExitHearthFacts sealed = stricter;
    sealed.failedWalkSeconds = SEALED_WALK_HEARTH_AFTER_SECONDS;
    Check("a member sealed in is let through here too",
          OffContinentHearthLetThrough(sealed) &&
              ExitFailureHearthStep(sealed) == ExitHearthStep::Cast);

    ExitHearthFacts same = InsideByFinder(0, 0);
    same.failedWalkSeconds = SEALED_WALK_HEARTH_AFTER_SECONDS;
    Check("a bind on the own map needs no exception", !OffContinentHearthLetThrough(same));

    ExitHearthFacts guest = stricter;
    guest.standinGuest = true;
    Check("a stand-in guest is still never withheld",
          ExitFailureHearthStep(guest) == ExitHearthStep::Cast);
}

void ACallerWithNoDoorKeepsItsRule()
{
    ExitHearthFacts facts = InsideByFinder(1, 0);
    facts.doorMapKnown = false;
    Check("a caller that leaves by no door is not asked about a map",
          ExitFailureHearthStep(facts) == ExitHearthStep::Cast);
}

}  // namespace

int main()
{
    TheCoreDecidesWhereAMemberComesOut();
    TheStoneIsMeasuredAgainstThatMap();
    ABindOnTheDoorsMapIsWithheldWhenTheOthersComeOutElsewhere();
    ACallerWithNoDoorKeepsItsRule();
    if (!failures)
        std::printf("a stone is measured against the map its member comes out on\n");
    return failures ? 1 : 0;
}
