/*
 * A road that turns back above itself.
 *
 * The survey's road from the foot of Blackrock Mountain to the door of the
 * Spire bends west out of the gorge, climbs a ramp and comes back east over the
 * gorge it left. The rule that picks the next point of a route measured on the
 * map alone, so a walker in the gorge was "nearest" to the road over its head:
 * the cursor went up there without it, and every aim after that was a point no
 * step from the floor could reach. It followed the road along the bottom until
 * it stood still.
 *
 * The points are the survey's own, every fourth of them. Compiled against
 * src/overseer_decisions.cpp; src/mod_overseer.cpp is read as text.
 */

#include "overseer_decisions.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using OverseerDecisions::RouteAim;
using OverseerDecisions::RouteCursor;
using OverseerDecisions::RouteLegLimits;
using OverseerDecisions::RouteLegRetreats;
using OverseerDecisions::RouteLegStep;
using OverseerDecisions::RoutePoint;

namespace
{
int failures = 0;

void Check(char const* what, bool held)
{
    if (held)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

RoutePoint At(float x, float y, float z)
{
    RoutePoint p;
    p.x = x;
    p.y = y;
    p.z = z;
    return p;
}

std::vector<RoutePoint> Road()
{
    float const points[][3] = {
        {-7919.f, -1354.f, 134.f}, {-7932.f, -1330.f, 134.f}, {-7943.f, -1322.f, 135.f},
        {-7970.f, -1328.f, 134.f}, {-7995.f, -1331.f, 135.f}, {-8027.f, -1328.f, 135.f},
        {-8043.f, -1322.f, 137.f}, {-8043.f, -1306.f, 134.f}, {-8044.f, -1286.f, 137.f},
        {-8044.f, -1266.f, 138.f}, {-8034.f, -1240.f, 135.f}, {-8027.f, -1226.f, 137.f},
        {-8018.f, -1213.f, 142.f}, {-8008.f, -1201.f, 148.f}, {-7998.f, -1188.f, 151.f},
        {-7992.f, -1173.f, 155.f}, {-7985.f, -1163.f, 159.f}, {-7975.f, -1151.f, 165.f},
        {-7961.f, -1144.f, 173.f}, {-7946.f, -1139.f, 180.f}, {-7930.f, -1137.f, 185.f},
        {-7914.f, -1137.f, 190.f}, {-7898.f, -1136.f, 195.f}, {-7882.f, -1135.f, 200.f},
        {-7866.f, -1135.f, 204.f}, {-7850.f, -1134.f, 207.f}, {-7834.f, -1134.f, 211.f},
        {-7818.f, -1133.f, 214.f}, {-7790.f, -1132.f, 215.f}, {-7768.f, -1123.f, 216.f},
        {-7751.f, -1113.f, 216.f}, {-7737.f, -1094.f, 217.f}, {-7714.f, -1092.f, 218.f},
        {-7705.f, -1112.f, 217.f}, {-7699.f, -1140.f, 216.f}, {-7690.f, -1166.f, 216.f},
        {-7683.f, -1189.f, 219.f}, {-7669.f, -1202.f, 222.f}, {-7655.f, -1210.f, 225.f},
        {-7641.f, -1218.f, 229.f}, {-7628.f, -1227.f, 232.f}, {-7616.f, -1237.f, 234.f},
        {-7613.f, -1254.f, 236.f}, {-7608.f, -1269.f, 239.f}, {-7596.f, -1280.f, 244.f},
        {-7580.f, -1282.f, 247.f}, {-7556.f, -1280.f, 250.f}, {-7541.f, -1287.f, 254.f},
        {-7531.f, -1298.f, 263.f}, {-7530.f, -1283.f, 273.f}, {-7546.f, -1280.f, 274.f},
        {-7570.f, -1278.f, 279.f}, {-7576.f, -1265.f, 280.f}, {-7578.f, -1246.f, 286.f},
        {-7555.f, -1237.f, 286.f}, {-7533.f, -1229.f, 286.f}, {-7525.f, -1228.f, 286.f},
    };
    std::vector<RoutePoint> road;
    for (auto const& p : points)
        road.push_back(At(p[0], p[1], p[2]));
    return road;
}

// The gorge from the end of the bend's short cut to where the walker stood
// still, all of it under the road.
std::vector<RoutePoint> Gorge()
{
    return {At(-7966.f, -1215.f, 146.f), At(-7950.f, -1197.f, 149.f),
            At(-7914.f, -1190.f, 147.f), At(-7887.f, -1194.f, 155.f),
            At(-7855.f, -1205.f, 155.f), At(-7839.f, -1219.f, 143.f),
            At(-7834.f, -1237.f, 142.f)};
}

void TheRoadOverheadIsNotReachedFromBelow()
{
    std::vector<RoutePoint> const road = Road();
    RouteLegLimits const limits;
    RouteCursor cursor;
    for (RoutePoint const& here : Gorge())
    {
        std::uint32_t const before = cursor.at;
        RouteAim const aim = RouteLegStep(cursor, road, here.x, here.y, limits, here.z);
        Check("a walker in the gorge has an aim", aim.hasAim && !aim.arrived);
        Check("the cursor never passes a point far above the walker",
              cursor.at == before ||
                  std::fabs(road[cursor.at].z - here.z) <= limits.levelYards);
        // The ramp ends near x -7930; east of -7900 the road runs over the gorge.
        Check("it is sent to the ramp and not along the bottom", aim.x < -7900.f);
    }
}

void AWalkerOnTheRoadGoesOn()
{
    std::vector<RoutePoint> const road = Road();
    RouteLegLimits const limits;
    RouteCursor cursor;
    std::uint32_t last = 0;
    for (RoutePoint const& here : road)
    {
        RouteAim const aim = RouteLegStep(cursor, road, here.x, here.y, limits, here.z);
        if (aim.arrived)
            break;
        Check("on the road there is always an aim ahead", aim.hasAim && aim.index > cursor.at);
        Check("and the cursor keeps up", cursor.at >= last);
        last = cursor.at;
    }
    RoutePoint const& end = road.back();
    Check("the road ends at its end",
          RouteLegStep(cursor, road, end.x, end.y, limits, end.z).arrived);
}

void UnderTheEndIsNotTheEnd()
{
    std::vector<RoutePoint> const road = Road();
    RouteCursor cursor;
    RoutePoint const& end = road.back();
    Check("standing far below the last point is not arriving",
          !RouteLegStep(cursor, road, end.x, end.y, RouteLegLimits(), end.z - 60.f).arrived);
}

void TheShorterReachesKeepTheRule()
{
    std::vector<RoutePoint> const road = Road();
    RoutePoint const here = At(-7834.f, -1237.f, 142.f);
    for (RouteLegLimits const& limits : RouteLegRetreats(RouteLegLimits()))
    {
        RouteCursor cursor;
        RouteAim const aim = RouteLegStep(cursor, road, here.x, here.y, limits, here.z);
        Check("a retreat along the route does not aim overhead either",
              aim.hasAim && aim.x < -7900.f);
    }
}

// On a bridge, in water, in a fall or on a mount in the air the height is not
// the road's for a while. The walker neither turns back nor stands.
void AMomentOffTheRoadsHeightChangesNothing()
{
    std::vector<RoutePoint> road;
    for (int i = 0; i < 100; ++i)
        road.push_back(At(float(i) * 10.f, 0.f, 0.f));
    RouteLegLimits const limits;
    RouteCursor cursor;
    RouteAim const before = RouteLegStep(cursor, road, 200.f, 0.f, limits, 0.f);
    std::uint32_t const at = cursor.at;
    for (unsigned poll = 0; poll < limits.offLevelPolls; ++poll)
    {
        RouteAim const aim =
            RouteLegStep(cursor, road, 200.f + float(poll), 0.f, limits, 60.f);
        Check("off the height the aim stays", aim.hasAim && aim.index == before.index);
        Check("and the cursor does not turn back", cursor.at == at);
    }
    // The survey itself is wrong here: the route is read on the map alone.
    RouteCursor flat;
    for (float x = 230.f; x < 990.f; x += 40.f)
    {
        RouteAim const aim = RouteLegStep(cursor, road, x, 0.f, limits, 60.f);
        RouteAim const old = RouteLegStep(flat, road, x, 0.f, limits);
        if (old.arrived)
            break;
        Check("after a while the flat rule speaks again", aim.index == old.index);
    }
    // Back on the road the height counts again.
    RouteLegStep(cursor, road, 960.f, 0.f, limits, 0.f);
    Check("a point at the walker's height ends it", cursor.offLevelPolls == 0);
}

// Every ten yards of this road climb eight. A lift goes straight up.
void ASteepRoadIsWalkedOn()
{
    std::vector<RoutePoint> road;
    for (int i = 0; i < 40; ++i)
        road.push_back(At(float(i) * 10.f, 0.f, float(i) * 8.f));
    road.push_back(At(395.f, 0.f, 500.f));
    road.push_back(At(500.f, 0.f, 500.f));
    RouteLegLimits const limits;
    RouteCursor cursor;
    for (std::size_t i = 0; i + 1 < road.size(); ++i)
    {
        RouteAim const aim =
            RouteLegStep(cursor, road, road[i].x, road[i].y, limits, road[i].z);
        Check("a steep road never aims at the walker's own feet", aim.index > cursor.at);
        if (i < 30)
            Check("and gives it a full step", aim.x - road[i].x >= limits.levelFreeYards);
        RouteCursor flat = cursor;
        Check("a plain climb is aimed up as far as on the map alone",
              aim.index == RouteLegStep(flat, road, road[i].x, road[i].y, limits).index);
    }
}

// The road climbs over a spur and comes down again at the walker's height. The
// far side was a good aim before, and it still is.
void ALevelPointBehindARiseIsStillAnAim()
{
    std::vector<RoutePoint> const road = {
        At(0.f, 0.f, 0.f),    At(10.f, 40.f, 15.f), At(20.f, 80.f, 40.f),
        At(60.f, 80.f, 45.f), At(80.f, 40.f, 20.f), At(100.f, 0.f, 2.f)};
    RouteCursor cursor;
    RouteAim const aim = RouteLegStep(cursor, road, 0.f, 0.f, RouteLegLimits(), 0.f);
    Check("a point at the walker's height behind a rise is aimed at", aim.index == 5);
}

void AReachedAimIsNotStoodOn()
{
    std::vector<RoutePoint> road;
    for (int i = 0; i < 100; ++i)
        road.push_back(At(float(i) * 10.f, 0.f, 0.f));
    RouteLegLimits const limits;
    RouteCursor cursor;
    RouteAim const kept = RouteLegStep(cursor, road, 200.f, 0.f, limits, 0.f);
    RouteLegStep(cursor, road, kept.x, kept.y, limits, 60.f);
    Check("off the height at the kept aim it goes on",
          RouteLegStep(cursor, road, kept.x, kept.y, limits, 60.f).index > kept.index);
}

// The survey may have the end of a road wrong, one point of it or two, while
// the point before is right. The walker stands on its aim and must arrive.
void AWrongHeightAtTheEndStillArrives()
{
    RouteLegLimits const limits;
    for (std::size_t wrong = 1; wrong <= 2; ++wrong)
    {
        std::vector<RoutePoint> road;
        for (int i = 0; i < 20; ++i)
            road.push_back(At(float(i) * 20.f, 0.f, 0.f));
        for (std::size_t i = road.size() - wrong; i < road.size(); ++i)
            road[i].z = 40.f;
        RouteCursor cursor;
        RoutePoint here = road.front();
        bool arrived = false;
        for (unsigned poll = 0; poll < 60 + 4 * limits.offLevelPolls && !arrived; ++poll)
        {
            RouteAim const aim = RouteLegStep(cursor, road, here.x, here.y, limits, 0.f);
            arrived = aim.arrived;
            if (aim.hasAim)
                here.x += std::fmin(10.f, aim.x - here.x);
        }
        Check("a wrong height at the end of the road does not hold the walker", arrived);
    }
}

void StandingUnderTheRoadNeverArrives()
{
    std::vector<RoutePoint> const road = Road();
    RouteLegLimits const limits;
    RouteCursor cursor;
    for (unsigned poll = 0; poll < 5 * limits.offLevelPolls; ++poll)
    {
        RouteAim const aim = RouteLegStep(cursor, road, -7834.f, -1237.f, limits, 142.f);
        Check("a walker under the road does not arrive by waiting", !aim.arrived);
        Check("and is still sent to the ramp", aim.hasAim && aim.x < -7900.f);
    }
}

void AMeasuredCorridorIsLeftAsItWas()
{
    std::vector<RoutePoint> const line = {At(0.f, 0.f, 0.f), At(100.f, 0.f, 60.f),
                                          At(200.f, 0.f, 120.f)};
    RouteLegLimits limits;
    limits.maxPointsAhead = 1;
    limits.advanceOnArrival = true;
    RouteCursor cursor;
    RouteAim const aim = RouteLegStep(cursor, line, 0.f, 0.f, limits, 0.f);
    Check("a measured corridor still moves on arrival", aim.hasAim && aim.index == 1);
}

void EveryCallerNamesTheHeight()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    unsigned calls = 0;
    for (std::size_t at = text.find("OverseerDecisions::RouteLegStep("); at != std::string::npos;
         at = text.find("OverseerDecisions::RouteLegStep(", at + 1))
    {
        ++calls;
        std::string const call = text.substr(at, text.find(");", at) - at);
        Check("a leg is chosen with the walker's own height",
              call.find("bot->GetPositionZ()") != std::string::npos);
    }
    Check("the legs are still chosen here", calls > 0);
}
}  // namespace

int main()
{
    TheRoadOverheadIsNotReachedFromBelow();
    AWalkerOnTheRoadGoesOn();
    UnderTheEndIsNotTheEnd();
    TheShorterReachesKeepTheRule();
    AMomentOffTheRoadsHeightChangesNothing();
    ASteepRoadIsWalkedOn();
    ALevelPointBehindARiseIsStillAnAim();
    AReachedAimIsNotStoodOn();
    AWrongHeightAtTheEndStillArrives();
    StandingUnderTheRoadNeverArrives();
    AMeasuredCorridorIsLeftAsItWas();
    EveryCallerNamesTheHeight();
    if (failures)
        return EXIT_FAILURE;
    std::printf("a road that turns back above itself is walked, not cut\n");
    return EXIT_SUCCESS;
}
