/*
 * The EXIT route the navmesh offers is not walked over lethal liquid
 * (wow-overseer#3283).
 *
 * Twice in six days a leader walked an EXIT leg in Lower Blackrock Spire into
 * magma. The navmesh route was complete, on the mesh at every point and ended
 * at the aim, but nothing sampled the straight legs between its corners for
 * liquid. A fake sampler stands in for the adapter's SurfaceAt here.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <vector>

using namespace OverseerDecisions;

namespace
{
int failures = 0;

void Check(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, wanted %s\n", what, got ? "true" : "false",
                want ? "true" : "false");
    ++failures;
}

// Dry ground at z = 0 everywhere, except a magma pool for x in [lo, hi].
struct Pool
{
    float lo, hi;
    float lo2{1e9f}, hi2{1e9f};
    unsigned asked{0};
    bool operator()(float x, float, float, float& out, bool& lethal)
    {
        ++asked;
        out = 0.f;
        lethal = (x >= lo && x <= hi) || (x >= lo2 && x <= hi2);
        return true;
    }
};

std::vector<RoutePoint> Route()
{
    return {{0.f, 0.f, 0.f}, {40.f, 0.f, 0.f}, {80.f, 0.f, 0.f}};
}

// What the adapter fills in: the reading as NavmeshExitRoute builds it, then
// the sampled leg fact.
NavmeshExitPathReading Reading(bool crosses)
{
    NavmeshExitPathReading r;
    r.computed = true;
    r.everyPointOnMesh = true;
    r.points = 3;
    r.endGapYards = 0.5f;
    r.longestLegYards = 40.f;
    r.legCrossesLethal = crosses;
    return r;
}
}  // namespace

int main()
{
    NavmeshExitPathLimits limits;

    // Magma between two dry corners (45..55 on the second leg; corners dry).
    Pool pool{45.f, 55.f};
    bool const crosses = RouteCrossesLethalLiquid(Route(), 4.f, 10.f, pool);
    Check("lethal between dry corners is seen", crosses, true);
    Check("route over magma is refused",
          ExitRouteWithoutSurvey(false, Reading(crosses), limits) == ExitRouteChoice::NoRoute,
          true);

    // A fully dry path is still accepted, and costs bounded samples.
    Pool dry{1000.f, 2000.f};
    bool const dryCrosses = RouteCrossesLethalLiquid(Route(), 4.f, 10.f, dry);
    Check("dry route crosses nothing", dryCrosses, false);
    Check("dry route is accepted",
          ExitRouteWithoutSurvey(false, Reading(dryCrosses), limits) == ExitRouteChoice::Navmesh,
          true);
    // 80 yards at 4 yard strides: (10 + 1) + (10 + 1) strides plus 2 leg starts.
    Check("dry 80 yard route costs 24 samples", dry.asked == 24, true);

    // Already standing in the pool: the first leg may wade out of it.
    Pool underFoot{-5.f, 10.f};
    Check("a character in magma may wade out",
          RouteCrossesLethalLiquid(Route(), 4.f, 10.f, underFoot), false);
    // The exemption is for the leg the character stands at the start of only.
    Pool laterPool{-5.f, 10.f, 45.f, 55.f};
    Check("magma on a later leg is still refused",
          RouteCrossesLethalLiquid(Route(), 4.f, 10.f, laterPool), true);

    // Unreadable surface refuses nothing.
    auto none = [](float, float, float, float&, bool&) { return false; };
    Check("no surface refuses nothing", RouteCrossesLethalLiquid(Route(), 4.f, 10.f, none), false);

    if (failures)
        return 1;
    std::puts("ok");
    return 0;
}
