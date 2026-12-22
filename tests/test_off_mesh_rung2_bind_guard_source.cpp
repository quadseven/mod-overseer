/* Source contract for the RUNG 2 bind guard's adapter wiring
 * (mod-overseer#1936): the rule is tested in
 * test_off_mesh_rung2_bind_guard.cpp; this pins what the adapter must do
 * for the rule ever to see its facts - the airborne guard records where
 * it set a character down, and the footing reading fills the bind, the
 * family leader and the set-down facts before it asks the rule. */

#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int Fail(char const* what)
{
    std::cerr << "off-mesh rung2 bind guard source: " << what << '\n';
    return EXIT_FAILURE;
}

bool InOrder(std::string const& text, std::initializer_list<char const*> parts)
{
    std::size_t at = 0;
    for (char const* part : parts)
    {
        at = text.find(part, at);
        if (at == std::string::npos)
            return false;
        ++at;
    }
    return true;
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    // The guard records the landing after the fall it orders, in the same
    // function that makes it.
    std::size_t const guardStart =
        text.find("    bool GuardAirborne(std::string const& name, Player* bot)");
    std::size_t const guardEnd = text.find("    void DriveBelowTerrainRecovery()", guardStart);
    if (guardStart == std::string::npos || guardEnd == std::string::npos)
        return Fail("GuardAirborne must sit just before DriveBelowTerrainRecovery");
    std::string const guard = text.substr(guardStart, guardEnd - guardStart);
    if (!InOrder(guard, {"motion->MoveFall()", "_airborneSetDowns[LowerName(name)]",
                         "std::time(nullptr)"}))
        return Fail("the guard must record the set-down and its time after the fall it orders");

    // The footing reading fills every new fact before it asks the rule.
    std::size_t const readStart = text.find("    bool ReadStalledFooting(");
    std::size_t const readEnd =
        text.find("OverseerDecisions::StallRecoveryStep(state, facts, limits)", readStart);
    if (readStart == std::string::npos || readEnd == std::string::npos)
        return Fail("ReadStalledFooting must ask StallRecoveryStep");
    std::string const reading = text.substr(readStart, readEnd - readStart);
    if (!InOrder(reading, {"facts.bindX = bot->m_homebindX", "facts.bindY = bot->m_homebindY",
                            "LoadFamilyRosters()", "ObjectAccessor::FindPlayerByName(",
                            "facts.hasFamilyLeader = true", "facts.leaderX",
                            "facts.leaderY", "_airborneSetDowns.find(lowered)",
                            "ReadAirborneSetDown(", "Reading::Clear",
                            "_airborneSetDowns.erase(setDown)",
                            "facts.offMeshFromAirborneSetDown",
                            "facts.airborneSetDownAt = setDown->second.at"}))
        return Fail("the reading must fill the bind, leader and set-down facts, in that "
                    "order, before asking the rule");

    std::cout << "off-mesh rung2 bind guard source: ok\n";
    return EXIT_SUCCESS;
}
