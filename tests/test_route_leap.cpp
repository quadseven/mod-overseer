/*
 * A SURVEY LEG THAT LEAPS UP THROUGH THE ROCK IS PRICED, NOT REFUSED
 * (mod-overseer#1534).
 *
 * The shipped travel survey holds walking legs whose recorded points climb tens
 * of yards within a few yards of ground. The recorded case leaves Undercity's
 * royal quarter: its second point stands 90 yards above its first, four yards
 * on. Nobody can walk that, and the planner took it for the short way out.
 *
 * Leaving such legs out would take the only recorded road from some places, so
 * they cost more instead: any way round wins, and only a journey with none is
 * still planned over one.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdint>
#include <cstdio>
#include <set>
#include <utility>
#include <vector>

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

RouteLeapLimits const LIM{};

// The first points of the recorded leg out of the royal quarter.
std::vector<RoutePoint> const OUT_OF_THE_QUARTER{
    {1290.f, 316.f, -57.f}, {1290.f, 320.f, 33.f}, {1297.f, 320.f, 34.f}, {1301.f, 320.f, 33.f}};

RouteLink Walk(std::uint32_t from, std::uint32_t to, float yards)
{
    RouteLink link;
    link.from = from;
    link.to = to;
    link.yards = yards;
    link.onFoot = true;
    return link;
}

RouteNode Node(std::uint32_t id, float x)
{
    RouteNode node;
    node.id = id;
    node.x = x;
    return node;
}

void TheRecordedLegLeapsUp()
{
    RouteLeap const leap = ReadRouteLeap(OUT_OF_THE_QUARTER, LIM);
    Check("the recorded leg: a leap up", leap.up);
    Check("the recorded leg: none down", !leap.down);
    std::vector<RoutePoint> const back(OUT_OF_THE_QUARTER.rbegin(), OUT_OF_THE_QUARTER.rend());
    RouteLeap const home = ReadRouteLeap(back, LIM);
    Check("the same leg walked back: a leap down and none up", home.down && !home.up);
}

void ASteepRoadIsNoLeap()
{
    // 20 yards up within ten is the bound; the same climb over more ground is a
    // road, and so is a stair of many small steps.
    Check("20 yards up: not a leap",
          !ReadRouteLeap({{0.f, 0.f, 0.f}, {4.f, 0.f, 20.f}}, LIM).up);
    Check("21 yards up: a leap", ReadRouteLeap({{0.f, 0.f, 0.f}, {4.f, 0.f, 21.f}}, LIM).up);
    Check("21 yards up over ten yards of ground: not a leap",
          !ReadRouteLeap({{0.f, 0.f, 0.f}, {10.f, 0.f, 21.f}}, LIM).up);
    std::vector<RoutePoint> stair;
    for (int i = 0; i < 40; ++i)
        stair.push_back({static_cast<float>(i) * 4.f, 0.f, static_cast<float>(i) * 3.f});
    Check("a stair of 117 yards in small steps: not a leap", !ReadRouteLeap(stair, LIM).up);
    Check("a leg with one point: not a leap", !ReadRouteLeap({{0.f, 0.f, 0.f}}, LIM).up);
    Check("a leg with no points: not a leap", !ReadRouteLeap({}, LIM).up);
}

void OnlyTheDirectionThatClimbsIsPricedAndOnlyOnce()
{
    std::vector<RouteLink> links{Walk(1, 2, 100.f), Walk(2, 1, 100.f), Walk(2, 3, 50.f)};
    std::set<std::pair<std::uint32_t, std::uint32_t>> known;
    RouteLeap up;
    up.up = true;
    Check("a leap up is news", PriceRouteLeap(links, known, 1, 2, up, LIM));
    Check("the leg that climbs costs the price more", links[0].yards == 100.f + LIM.priceYards);
    Check("the way down keeps its cost", links[1].yards == 100.f);
    Check("another leg keeps its cost", links[2].yards == 50.f);
    Check("read again: no news", !PriceRouteLeap(links, known, 1, 2, up, LIM));
    Check("read again: not priced twice", links[0].yards == 100.f + LIM.priceYards);

    // The survey marks both directions read after reading one, so a leg read on
    // its way down must price the way back up.
    RouteLeap down;
    down.down = true;
    Check("the same leg read downward is no news", !PriceRouteLeap(links, known, 2, 1, down, LIM));
    std::set<std::pair<std::uint32_t, std::uint32_t>> none;
    std::vector<RouteLink> fresh{Walk(1, 2, 100.f), Walk(2, 1, 100.f)};
    Check("a leg first read downward is news", PriceRouteLeap(fresh, none, 2, 1, down, LIM));
    Check("a leg first read downward prices the way up",
          fresh[0].yards == 100.f + LIM.priceYards && fresh[1].yards == 100.f);

    std::vector<RouteLink> refused{Walk(1, 2, -1.f)};
    std::set<std::pair<std::uint32_t, std::uint32_t>> empty;
    PriceRouteLeap(refused, empty, 1, 2, up, LIM);
    Check("a link the survey refused stays refused", refused[0].yards < 0.f);
    Check("a leg that does not leap is no news",
          !PriceRouteLeap(links, known, 2, 3, RouteLeap{}, LIM));
}

// Four nodes in a row; 1 to 4 is the leap, 1-2-3-4 the long way.
void AWayRoundWinsAndAnOnlyRoadStays()
{
    std::vector<RouteNode> const nodes{Node(1, 0.f), Node(2, 400.f), Node(3, 800.f),
                                       Node(4, 1200.f)};
    std::vector<RouteLink> links{Walk(1, 4, 1200.f), Walk(1, 2, 900.f), Walk(2, 3, 900.f),
                                 Walk(3, 4, 900.f)};
    RoutePlanLimits limits;
    RoutePlan const before = PlanFootRoute(nodes, links, 0, 0.f, 0.f, 1200.f, 0.f, limits);
    Check("before the leap is known: straight over it", before.nodes.size() == 2);

    std::set<std::pair<std::uint32_t, std::uint32_t>> known;
    RouteLeap up;
    up.up = true;
    PriceRouteLeap(links, known, 1, 4, up, LIM);
    RoutePlan const round = PlanFootRoute(nodes, links, 0, 0.f, 0.f, 1200.f, 0.f, limits);
    Check("priced: the long way round", round.nodes.size() == 4 && round.yards == 2700.f);
    Check("priced: no leap on the plan", RouteLeapsOnPlan(round.nodes, known) == 0);

    std::vector<RouteLink> only{links[0]};
    RoutePlan const through = PlanFootRoute(nodes, only, 0, 0.f, 0.f, 1200.f, 0.f, limits);
    Check("priced with no way round: still a road",
          through.verdict == RoutePlanVerdict::Planned && through.nodes.size() == 2);
    Check("and the plan says one leap", RouteLeapsOnPlan(through.nodes, known) == 1);
}
}  // namespace

int main()
{
    TheRecordedLegLeapsUp();
    ASteepRoadIsNoLeap();
    OnlyTheDirectionThatClimbsIsPricedAndOnlyOnce();
    AWayRoundWinsAndAnOnlyRoadStays();
    if (failures)
        std::printf("route leap: %d failures\n", failures);
    else
        std::printf("route leap: ok\n");
    return failures ? 1 : 0;
}
