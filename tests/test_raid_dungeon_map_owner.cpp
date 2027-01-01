/*
 * A dungeon run never owns a map its family's raid run is on.
 *
 * On the Upper Spire, while the family's raid run was in CLEAR, the five-man
 * dungeon coordinator adopted the instance at CLEARING and, on the next poll,
 * turned it to EXIT because the family's job was not 'dungeon'. That walked the
 * raid out of its own instance. While the same family's raid run is in ENTER,
 * HOLD, CLEAR or RECOVER on a map, the raid run alone owns that map: the
 * dungeon coordinator neither adopts nor ends a run there.
 */

#include "overseer_decisions.h"

#include <cstdio>

using OverseerDecisions::RaidRunOwnsDungeonMap;
using OverseerDecisions::RaidRunPhase;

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

void TheRaidOwnsItsMapFromEnterThroughRecover()
{
    Check("ENTER owns the raid's map",
          RaidRunOwnsDungeonMap(RaidRunPhase::Enter, 229, 229));
    Check("HOLD owns the raid's map",
          RaidRunOwnsDungeonMap(RaidRunPhase::Hold, 229, 229));
    Check("CLEAR owns the raid's map",
          RaidRunOwnsDungeonMap(RaidRunPhase::Clear, 229, 229));
    Check("RECOVER owns the raid's map",
          RaidRunOwnsDungeonMap(RaidRunPhase::Recover, 229, 229));
}

void TheRaidOwnsNoMapBeforeEnter()
{
    Check("IDLE owns no map", !RaidRunOwnsDungeonMap(RaidRunPhase::Idle, 229, 229));
    Check("FORM owns no map", !RaidRunOwnsDungeonMap(RaidRunPhase::Form, 229, 229));
    Check("ASSEMBLE owns no map",
          !RaidRunOwnsDungeonMap(RaidRunPhase::Assemble, 229, 229));
    Check("RESTAGE owns no map",
          !RaidRunOwnsDungeonMap(RaidRunPhase::Restage, 229, 229));
}

void TheRaidOwnsOnlyItsOwnMap()
{
    Check("CLEAR on another map owns nothing here",
          !RaidRunOwnsDungeonMap(RaidRunPhase::Clear, 229, 409));
    Check("ENTER on another map owns nothing here",
          !RaidRunOwnsDungeonMap(RaidRunPhase::Enter, 36, 229));
    Check("no raid map owns nothing",
          !RaidRunOwnsDungeonMap(RaidRunPhase::Clear, 0, 0));
    Check("no dungeon map owns nothing",
          !RaidRunOwnsDungeonMap(RaidRunPhase::Clear, 229, 0));
}

}  // namespace

int main()
{
    TheRaidOwnsItsMapFromEnterThroughRecover();
    TheRaidOwnsNoMapBeforeEnter();
    TheRaidOwnsOnlyItsOwnMap();
    if (failures)
    {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("raid run dungeon map owner: all checks passed\n");
    return 0;
}
