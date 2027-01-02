/*
 * Source contract for the dungeon coordinator yielding to the same family's
 * raid run.
 *
 * The rule is proved in test_raid_dungeon_map_owner.cpp. What only the adapter
 * can get wrong is whether it asks the rule at the two places that walked a
 * raid out of the Upper Spire:
 *
 *   - before adoption, in the block that logs "is already inside a dungeon run
 *     on map";
 *   - before the job-left-dungeon EXIT block that logs "job left 'dungeon' while
 *     the party was inside".
 *
 * Both must ask OverseerDecisions::RaidRunOwnsDungeonMap through the family's
 * own raid run and its door's inside map.
 */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int Fail(char const* what)
{
    std::cerr << "FAIL " << what << "\n";
    return EXIT_FAILURE;
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    std::size_t const helper = text.find("bool RaidRunOwnsFamilyMap(std::string const& family, unsigned mapId) const");
    if (helper == std::string::npos)
        return Fail("DriveDungeonRunFor must ask a family raid map helper");
    std::size_t const decision = text.find("OverseerDecisions::RaidRunOwnsDungeonMap(", helper);
    if (decision == std::string::npos)
        return Fail("the family raid map helper must ask RaidRunOwnsDungeonMap");

    std::size_t const adoptGuard = text.find("if (RaidRunOwnsFamilyMap(family, activeInside->GetMapId()))");
    std::size_t const adoptLog = text.find("is already inside a dungeon run on map");
    if (adoptGuard == std::string::npos || adoptLog == std::string::npos)
        return Fail("the adoption block must check the family raid map before it adopts");
    if (adoptGuard > adoptLog)
        return Fail("the family raid map check must come before the adoption log");

    std::size_t const endGuard = text.find("if (RaidRunOwnsFamilyMap(family, portal->insideMapId))");
    std::size_t const endLog = text.find("job left 'dungeon' while the party was inside");
    if (endGuard == std::string::npos || endLog == std::string::npos)
        return Fail("the EXIT block must check the family raid map before it ends the run");
    if (endGuard > endLog)
        return Fail("the family raid map check must come before the job-left-dungeon EXIT block");

    std::cout << "the dungeon coordinator leaves a family raid's map to the raid run\n";
    return EXIT_SUCCESS;
}
