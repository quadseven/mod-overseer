/*
 * Source contract for the walk out of the room a portal into Stormwind lands in
 * (#2077). The rule itself is tested in test_portal_room_gate.cpp; this pins where
 * the walk drive asks it: before a route is planned, for a place and a creature
 * alike, and with the route planned again behind the gate.
 */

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
    std::cerr << "FAIL " << what << "\n";
    return EXIT_FAILURE;
}

bool InOrder(std::string const& text, std::initializer_list<char const*> needles)
{
    std::size_t cursor = 0;
    for (char const* needle : needles)
    {
        cursor = text.find(needle, cursor);
        if (cursor == std::string::npos)
            return false;
        cursor += std::char_traits<char>::length(needle);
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
    std::size_t const start = text.find("    void DriveTravel()");
    if (start == std::string::npos)
        return Fail("cannot find DriveTravel");
    std::string const drive = text.substr(start, text.find("\n    }\n", start) - start);

    if (!InOrder(drive, {"PortalRoomStepFor(", "state.gateReports)", "PortalRoomStep::None)",
                         "state.gateReports = 0;", "PortalRoomStep::GiveUp)",
                         "_travelAims.Refuse(name, target, OverseerDecisions::PortalRoomGateRefused)",
                         "_travelAims.Release(name, OverseerDecisions::PortalRoomGateRefused)",
                         "continue;", "PortalRoomStep::Report)", "++state.gateReports;",
                         "state.routePlanned = false;", "state.route.clear();",
                         "StepThroughAreaTrigger(", "PortalRoom::GATE_TRIGGER", "continue;",
                         "bool const toTheGate ="}))
        return Fail("the gate is reported, counted, and given up with its own reason");
    if (!InOrder(drive, {"bool const toTheGate =", "if (!toTheGate)",
                         "if (ConsiderFlight(name, bot, botAI, pos, distance, state))",
                         "if (!toTheGate && IsCatchingUp(name)", "FarCatchUpWalk(", "JudgeLoneLeg(",
                         "road.walkYards = toTheGate ? 0.f : distance;", "ErrandRoadJudges(road)",
                         "if (!entry && !toTheGate)", "PlanRouteOnce("}))
        return Fail("a far aim in the room reports the gate before a flight, a hold or a road");
    if (!InOrder(drive, {"bool const onRoute = toTheGate ||", "uint32 const moverEntry = onRoute ||",
                         "toTheGate ? GroundedStep(bot, gate, aimAt)"}))
        return Fail("a walk in the room steps to the gate, also when a creature is its aim");

    std::cout << "test_portal_room_gate_source: all passed\n";
    return EXIT_SUCCESS;
}
