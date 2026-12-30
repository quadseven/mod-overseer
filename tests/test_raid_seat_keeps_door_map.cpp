/*
 * A seat of a raid that stands on the map of the raid's door is not sent over the sea
 * to a leader who is still on the other side: the raid meets at the door. Only a
 * dungeon's door was asked for, so a seat that had come by its stone was shipped away.
 *
 * Compiled against src/overseer_decisions.cpp.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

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

void WhereTheRaidMeets()
{
    Check("the Upper Spire meets on map 0", RaidDoorIsOnMap("raid:ubrs", 0));
    Check("the Molten Core too", RaidDoorIsOnMap("raid:moltencore", 0));
    Check("not on the other continent", !RaidDoorIsOnMap("raid:ubrs", 1));
    Check("nor on the raid's own map", !RaidDoorIsOnMap("raid:ubrs", 229));
    Check("a dungeon job is no raid", !RaidDoorIsOnMap("dungeon:scholomance", 0));
    Check("a raid without a known door keeps nobody", !RaidDoorIsOnMap("raid:nowhere", 0));
    Check("no job keeps nobody", !RaidDoorIsOnMap("", 0) && !RaidDoorIsOnMap("quest", 0));
}

void WhatItDoesToTheSeat()
{
    StrandedFacts seat;
    seat.readable = seat.alive = true;
    seat.memberMap = 0;
    seat.leaderMap = 1;
    seat.transportServes = true;
    Check("before: it sails to its leader", DecideStrandedWay(seat) == StrandedWay::Sail);
    StrandedOwners owners;
    owners.familyComesHere = RaidDoorIsOnMap("raid:ubrs", seat.memberMap);
    seat.familyOwnsTheWay = WhoOwnsStrandedWay(owners) != StrandedOwner::Nobody;
    Check("now it stays on the door's map", DecideStrandedWay(seat) == StrandedWay::StandDown);
    seat.aboard = true;
    Check("a passenger still rides to the end", DecideStrandedWay(seat) == StrandedWay::Sail);

    StrandedFacts far;
    far.readable = far.alive = true;
    far.memberMap = 1;
    far.leaderMap = 0;
    far.transportServes = true;
    owners.familyComesHere = RaidDoorIsOnMap("raid:ubrs", far.memberMap);
    far.familyOwnsTheWay = WhoOwnsStrandedWay(owners) != StrandedOwner::Nobody;
    Check("a seat on the wrong side still comes over",
          DecideStrandedWay(far) == StrandedWay::Sail);
}

void TheAdapterAsks()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::size_t const start = text.find("    bool DriveStrandedMember(Player* p,");
    std::size_t const end = text.find("\n    }\n", start);
    std::string const body = start == std::string::npos ? "" : text.substr(start, end - start);
    std::size_t const asked = body.find("OverseerDecisions::RaidDoorIsOnMap(leaderJob, p->GetMapId())");
    std::size_t const used = body.find("owners.familyComesHere = familyComesHere;");
    Check("the drive asks the raid's door before it decides",
          asked != std::string::npos && used != std::string::npos && asked < used);
    Check("whether the finder is the default is no question for a raid",
          body.find("if (split && !FinderIsDefault())") == std::string::npos);
}

}  // namespace

int main()
{
    WhereTheRaidMeets();
    WhatItDoesToTheSeat();
    TheAdapterAsks();
    if (failures)
        return 1;
    std::printf("a raid seat keeps the door's map: all checks passed\n");
    return 0;
}
