/*
 * Source contract for #1789. The decisions are pinned by
 * test_raid_town_trip.cpp; this file pins the wiring:
 *
 *  - the town-trip drive ends the trip, right after the dungeon-run check,
 *    when any member's raid run phase owns the party;
 *  - EndTownTrip and SettleTownTripMember give the column back through
 *    ReleaseTownTripAim, never a bare Release;
 *  - ReleaseTownTripAim asks TownTripMayRelease with the claim's owner.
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

std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)), std::istreambuf_iterator<char>());

    std::string const end = Body(text, "    void EndTownTrip(TownTripState& trip");
    if (end.empty())
        return Fail("EndTownTrip not found");
    if (end.find("_travelAims.ReleaseTownTripAim(name, \"the town trip ending\")") == std::string::npos)
        return Fail("EndTownTrip must give the column back through ReleaseTownTripAim");
    if (end.find("_travelAims.Release(name") != std::string::npos)
        return Fail("EndTownTrip must not release a member's aim whoever holds it");
    if (end.find("trip.stoodSince.count(name) > 0") == std::string::npos)
        return Fail("EndTownTrip must only record a town trip row for a member that stood at the counter");

    std::string const settle = Body(text, "    void SettleTownTripMember(TownTripState& trip");
    if (settle.find("_travelAims.ReleaseTownTripAim(name,") == std::string::npos ||
        settle.find("_travelAims.Release(name") != std::string::npos)
        return Fail("SettleTownTripMember must release through ReleaseTownTripAim only");

    std::string const release = Body(text, "    void ReleaseTownTripAim(std::string const& name");
    if (release.find("MovementOwner().HeldBy(name, owner)") == std::string::npos ||
        release.find("OverseerDecisions::TownTripMayRelease(held, owner)") == std::string::npos)
        return Fail("ReleaseTownTripAim must ask TownTripMayRelease with the claim's owner");

    std::size_t const dungeon = text.find("EndTownTrip(trip, members, \"a dungeon run owns the party now\");");
    std::size_t const raid = text.find("EndTownTrip(trip, members, \"a raid run past FORM owns the party now\");");
    if (dungeon == std::string::npos || raid == std::string::npos)
        return Fail("the town-trip drive must end the trip for a dungeon run and a raid run past FORM");
    std::size_t const check = text.rfind("OverseerDecisions::RaidRunOwnsTheParty(phase->second)", raid);
    if (check == std::string::npos || check < dungeon || raid - dungeon > 1200)
        return Fail("the raid check must follow the dungeon-run check and use RaidRunOwnsTheParty");

    std::cout << "the town-trip drive yields to a raid run past FORM and releases only its own aim\n";
    return EXIT_SUCCESS;
}
