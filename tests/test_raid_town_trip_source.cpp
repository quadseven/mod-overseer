/*
 * Source contract for #1789. The decisions are pinned by
 * test_raid_town_trip.cpp; this file pins the wiring:
 *
 *  - the town-trip drive ends the trip, right after the dungeon-run check,
 *    when any member's raid run phase owns the party;
 *  - EndTownTrip and SettleTownTripMember give the column back through
 *    ReleaseTownTripAim, never a bare Release;
 *  - ReleaseTownTripAim asks TownTripMayRelease with the owner of the claim on
 *    the trip's own counter, and leaves a column that has moved on (#1958);
 *  - the escort the trip took ends through the same door, not a bare Release
 *    that drops whatever stands in the column by then (#1958).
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
    if (end.find("_travelAims.ReleaseTownTripAim(name, TownTripAimFor(trip.role), \"the town trip ending\")") ==
        std::string::npos)
        return Fail("EndTownTrip must give the column back through ReleaseTownTripAim");
    if (end.find("_travelAims.Release(name") != std::string::npos)
        return Fail("EndTownTrip must not release a member's aim whoever holds it");
    if (end.find("trip.stoodSince.count(name) > 0") == std::string::npos)
        return Fail("EndTownTrip must only record a town trip row for a member that stood at the counter");

    std::string const settle = Body(text, "    void SettleTownTripMember(TownTripState& trip");
    if (settle.find("_travelAims.ReleaseTownTripAim(name, TownTripAimFor(trip.role),") ==
            std::string::npos ||
        settle.find("_travelAims.Release(name") != std::string::npos)
        return Fail("SettleTownTripMember must release through ReleaseTownTripAim only");

    std::string const release = Body(text, "    void ReleaseTownTripAim(std::string const& name");
    if (release.find("MovementOwner().ClaimedBy(name, aim, owner)") == std::string::npos ||
        release.find("OverseerDecisions::TownTripMayRelease(held, owner)") == std::string::npos)
        return Fail("ReleaseTownTripAim must ask TownTripMayRelease about the claim on the trip's aim");
    if (release.find("if (CurrentTravelNpc(name) != aim)") == std::string::npos ||
        release.find("MovementOwner().ForgetLeftover(name, aim);") == std::string::npos)
        return Fail("ReleaseTownTripAim must leave an aim written over the trip's in place");

    std::string const escort = Body(text, "    void EscortTowardWithOwner(std::string const& name");
    if (escort.find("escort.townTrip = owner == OverseerDecisions::TravelOwner::TownTrip;") ==
        std::string::npos)
        return Fail("an escort must remember that a town trip took it");
    // The walk to a boat takes over whatever escort is there; left marked as the
    // trip's, its end would leave the berth aim standing.
    if (text.find("escort.townTrip = false;\n                escort.crossing = true;") ==
        std::string::npos)
        return Fail("a walk to a boat must not end as a town trip's escort");
    std::string const over = Body(text, "    void EndOneEscort(std::string const& name, bool granted)");
    std::size_t const asked = over.find("escort->second.townTrip)");
    std::size_t const own = over.find("_travelAims.ReleaseTownTripAim(name, escort->second.aim,");
    if (asked == std::string::npos || own == std::string::npos || own < asked)
        return Fail("a town trip's escort must end through ReleaseTownTripAim");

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
