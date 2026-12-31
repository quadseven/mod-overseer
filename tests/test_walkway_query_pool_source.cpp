/*
 * The walkway leg searches with its own, wider node pool (#1557).
 *
 * The map's shared query has 1024 nodes, too few for a search from the ramps
 * inside Blackrock Mountain to Lothos (see tests/test_walkway_query_pool.cpp
 * for the replay numbers). This pins the wiring: MoltenCoreWalkwayLeg does not
 * use the map's query, builds one with W::QUERY_NODES, holds the corridor in
 * W::MAX_CORRIDOR_POLYS, and logs why a search found no route.
 */

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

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

std::string ReadSource()
{
    std::ifstream file("src/mod_overseer.cpp");
    return std::string(std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>());
}

std::string Between(std::string const& source, std::string const& start,
                    std::string const& end)
{
    std::string::size_type first = source.find(start);
    if (first == std::string::npos)
        return {};
    first += start.size();
    std::string::size_type last = source.find(end, first);
    return last == std::string::npos ? std::string() : source.substr(first, last - first);
}

bool Has(std::string const& text, std::string const& needle)
{
    return text.find(needle) != std::string::npos;
}
}

int main()
{
    std::string const source = ReadSource();
    Check("source is readable", !source.empty());

    std::string const leg = Between(source, "enum class MoltenCoreWalkwayLegResult",
                                    "THE WAY ROUND AN OBSTACLE (#316)");
    Check("the walkway leg is found", !leg.empty());
    Check("the walkway leg does not search with the map's shared query",
          !Has(leg, "GetNavMeshQuery()"));
    Check("the walkway leg builds its own query with QUERY_NODES",
          Has(leg, "init(mesh, W::QUERY_NODES)"));
    Check("the walkway leg rebinds its query when the map's navmesh changes",
          Has(leg, "boundTo != mesh"));
    Check("the corridor is sized by MAX_CORRIDOR_POLYS",
          Has(leg, "corridor[W::MAX_CORRIDOR_POLYS]") && !Has(leg, "MAX_POLYS = 256"));
    Check("the custom walkway step proves physical footing and a clear body-height path",
          Has(leg, "GroundHolds(bot, pick.point.x, pick.point.y, footing, nullptr,") &&
              Has(leg, "NothingInTheWay(bot, pick.point.x, pick.point.y, footing)") &&
              Has(leg, "WalkwayStepHasPhysicalSupport"));
    Check("the custom walkway step uses its measured floor height",
          Has(leg, "WorldPosition(want.GetMapId(), pick.point.x, pick.point.y, footing)"));
    std::string const groundedStep = Between(
        source, "static bool GroundedStep(Player* bot",
        "// 2. AND OTHERWISE A SHORT STEP, OVER GROUND THAT HOLDS.");
    std::string::size_type const walkwayRefusal =
        groundedStep.find("if (walkway == MoltenCoreWalkwayLegResult::Refused)");
    std::string::size_type const stockRoute =
        groundedStep.find("if (NavmeshRoutes(bot, wx, wy, wz))");
    Check("an unsafe special walkway route cannot fall through to stock navmesh movement",
          walkwayRefusal != std::string::npos && stockRoute != std::string::npos &&
              walkwayRefusal < stockRoute &&
              Has(groundedStep, "if (walkway == MoltenCoreWalkwayLegResult::Refused)\n            return false;"));
    Check("a Lothos creature aim cannot bypass the guarded waypoint walk",
          Has(source, "bool const moltenCoreWalkwayAim =\n                entry && pos.GetMapId() == bot->GetMapId()") &&
              Has(source, "uint32 const moverEntry = onRoute || moltenCoreWalkwayAim ? 0 : entry;") &&
              Has(source, "OverseerDecisions::AimOnMoltenCoreWalkway("));
    Check("a search that found no route is named in the log",
          Has(leg, "WalkwayCorridorRefusal(") && Has(leg, "DT_OUT_OF_NODES") &&
              Has(leg, "DT_BUFFER_TOO_SMALL"));
    Check("the log throttles are per thread, not shared unlocked across map threads",
          Has(leg, "thread_local std::map<std::string, std::time_t> saidRefused") &&
              Has(leg, "thread_local std::map<std::string, std::time_t> said;") &&
              !Has(leg, "static std::map<std::string, std::time_t>"));

    if (failures == 0)
        std::printf("test_walkway_query_pool_source: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
