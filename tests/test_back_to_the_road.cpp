// A walker off its road with no whole path ahead goes back to its own road.

#include "overseer_decisions.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

using namespace OverseerDecisions;

namespace
{
using P = RoutePoint;
int failures = 0;
void Check(bool ok, char const* what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++failures;
}

P At(float x, float y, float z)
{
    P p;
    p.x = x;
    p.y = y;
    p.z = z;
    return p;
}

// A straight level road, a point every 20 yards.
std::vector<P> Road()
{
    std::vector<P> road;
    for (int i = 0; i <= 40; ++i)
        road.push_back(At(20.f * i, 0.f, 0.f));
    return road;
}

RouteLegLimits Limits()
{
    RouteLegLimits limits;
    limits.lookaheadYards = 250.f;
    limits.arrivedYards = 12.f;
    return limits;
}

RouteCursor AtPoint(std::uint32_t at)
{
    RouteCursor cursor;
    cursor.at = at;
    return cursor;
}

bool Always(P const&) { return true; }
bool Never(P const&) { return false; }

void AWalkerOnALedgeGoesBack()
{
    std::vector<P> const road = Road();
    RoadReturnMemory memory;
    // The ledge: beside point 10, 60 yards up. The nearest points have no path.
    auto const from8 = [](P const& p) { return p.x <= 160.f; };
    WholeRoadAim aim = NearestWholeRoadBehind(memory, 1, AtPoint(10), road, 200.f, 30.f, 60.f,
                                              Limits(), from8);
    Check(aim.found && aim.index == 8, "it goes to the nearest point it has a whole path to");
    Check(aim.searches == 3, "and asks the nearer ones first");

    aim = NearestWholeRoadBehind(memory, 1, AtPoint(10), road, 180.f, 20.f, 30.f, Limits(), from8);
    Check(aim.found && aim.index == 8 && aim.searches == 1, "on the way it keeps that point");

    aim = NearestWholeRoadBehind(memory, 1, AtPoint(10), road, 160.f, 1.f, 0.f, Limits(), Always);
    Check(!aim.found && !memory.going, "back on its road the return is over");
}

void AWalkerOnItsRoadStays()
{
    std::vector<P> const road = Road();
    RoadReturnMemory memory;
    WholeRoadAim const aim =
        NearestWholeRoadBehind(memory, 1, AtPoint(10), road, 210.f, 15.f, 5.f, Limits(), Always);
    Check(!aim.found && aim.searches == 0, "a walker on its road is not sent back");
    Check(YardsOffRoad(AtPoint(10), road, 210.f, 0.f, 0.f, 250.f) < 0.01f,
          "between two points is on the road");
    Check(std::fabs(YardsOffRoad(AtPoint(10), road, 210.f, 0.f, 60.f, 250.f) - 60.f) < 0.01f,
          "height counts");
}

void ABrokenRoadIsNotWalkedToAndFro()
{
    std::vector<P> const road = Road();
    RoadReturnMemory memory;
    unsigned returns = 0;
    for (int round = 0; round < 6; ++round)
    {
        if (NearestWholeRoadBehind(memory, 1, AtPoint(10), road, 200.f, 30.f, 60.f, Limits(),
                                   Always)
                .found)
            ++returns;
        NearestWholeRoadBehind(memory, 1, AtPoint(10), road, 200.f, 0.f, 0.f, Limits(), Always);
    }
    Check(returns == ROAD_RETURN_TIMES, "a few times for one plan and no more");
    WholeRoadAim const anew = NearestWholeRoadBehind(memory, 2, AtPoint(10), road, 200.f, 30.f,
                                                     60.f, Limits(), Always);
    Check(anew.found,
          "a new plan counts anew");
}

void WhereNothingIsWhole()
{
    std::vector<P> const road = Road();
    RoadReturnMemory memory;
    WholeRoadAim aim =
        NearestWholeRoadBehind(memory, 1, AtPoint(20), road, 400.f, 30.f, 60.f, Limits(), Never);
    Check(!aim.found && aim.searches == ROAD_RETURN_SEARCHES, "the questions of one poll end");
    aim = NearestWholeRoadBehind(memory, 1, AtPoint(20), road, 402.f, 30.f, 60.f, Limits(), Never);
    Check(!aim.found && aim.searches == 0, "and are not put again where it stands");
    Check(memory.returns == 0, "no return is spent on it");
}

void NothingToGoBackTo()
{
    RoadReturnMemory memory;
    WholeRoadAim const none =
        NearestWholeRoadBehind(memory, 1, AtPoint(0), {}, 0.f, 0.f, 90.f, Limits(), Always);
    Check(!none.found, "no road, no way back");
    RouteLegLimits measured = Limits();
    measured.advanceOnArrival = true;
    Check(!NearestWholeRoadBehind(memory, 1, AtPoint(5), Road(), 100.f, 0.f, 90.f, measured, Always)
               .found,
          "a measured corridor keeps its own rule");
}
}  // namespace

int main()
{
    AWalkerOnALedgeGoesBack();
    AWalkerOnItsRoadStays();
    ABrokenRoadIsNotWalkedToAndFro();
    WhereNothingIsWhole();
    NothingToGoBackTo();
    if (failures)
        std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
