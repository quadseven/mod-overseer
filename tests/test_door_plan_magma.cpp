/*
 * No waypoint of a plan to the Molten Core door lies on magma (#1573).
 *
 * tests/fixtures/door_plan/blackrock.txt holds the shipped travel survey round
 * Blackrock Mountain, every waypoint with the navmesh area under it, read off
 * the pinned core's tiles. This test plans to the door from every node with the
 * module's own planner and links, and names each planned leg that has a
 * waypoint on magma or slime.
 *
 * Two shipped legs do touch magma: 245 to 2587 and 245 to 3380. No first plan to
 * the door uses them. A walker that died on the road from 245 to 1701 is planned
 * over 245 to 3380, and the last test names that leg.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else, and it reads
 * the fixture, so run it from the repository root.
 */

#include "overseer_decisions.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace OverseerDecisions;
namespace W = OverseerDecisions::MoltenCoreWalkway;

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

using Leg = std::pair<std::uint32_t, std::uint32_t>;

constexpr unsigned MAGMA = 0x02;
constexpr unsigned SLIME = 0x04;

struct Survey
{
    std::vector<RouteNode> nodes;
    std::vector<RouteLink> links;
    std::map<Leg, std::vector<unsigned>> waypoints;   // the area under each one
    std::vector<unsigned> deaths;
};

Survey Load()
{
    Survey s;
    std::ifstream in("tests/fixtures/door_plan/blackrock.txt");
    std::string line;
    while (std::getline(in, line))
    {
        std::istringstream row(line);
        std::string kind;
        row >> kind;
        float x = 0.f;
        float y = 0.f;
        float z = 0.f;
        unsigned flags = 0;
        if (kind == "node")
        {
            RouteNode node;
            node.mapId = W::MAP_ID;
            row >> node.id >> node.x >> node.y >> node.z;
            s.nodes.push_back(node);
        }
        else if (kind == "link")
        {
            RouteLink link;
            row >> link.from >> link.to >> link.yards;
            link.onFoot = true;
            s.links.push_back(link);
        }
        else if (kind == "point")
        {
            Leg leg;
            unsigned nr = 0;
            row >> leg.first >> leg.second >> nr >> x >> y >> z >> flags;
            s.waypoints[leg].push_back(flags);
        }
        else if (kind == "death")
        {
            row >> x >> y >> z >> flags;
            s.deaths.push_back(flags);
        }
    }
    return s;
}

bool OnMagma(std::vector<unsigned> const& waypoints)
{
    for (unsigned flags : waypoints)
        if (flags & (MAGMA | SLIME))
            return true;
    return false;
}

// Every leg a plan to the door walks, from any node of the survey.
std::set<Leg> DoorPlanLegs(Survey const& s, std::size_t& planned)
{
    std::vector<RouteLink> links = s.links;
    DropBogusDoorLinks(links, W::MAP_ID, W::LOTHOS_X, W::LOTHOS_Y, W::LOTHOS_Z);
    std::set<Leg> legs;
    planned = 0;
    for (RouteNode const& start : s.nodes)
    {
        RoutePlan const plan = PlanFootRoute(s.nodes, links, W::MAP_ID, start.x, start.y,
                                             W::LOTHOS_X, W::LOTHOS_Y, RoutePlanLimits{});
        if (plan.verdict != RoutePlanVerdict::Planned)
            continue;
        ++planned;
        for (std::size_t i = 1; i < plan.nodes.size(); ++i)
            legs.insert({plan.nodes[i - 1], plan.nodes[i]});
    }
    return legs;
}

std::set<Leg> LegsOnMagma(Survey const& s, std::set<Leg> const& legs)
{
    std::set<Leg> bad;
    for (Leg const& leg : legs)
    {
        auto const it = s.waypoints.find(leg);
        if (it == s.waypoints.end())
        {
            std::printf("leg %u to %u has no waypoints in the fixture\n", leg.first, leg.second);
            Check("every planned leg has its waypoints in the fixture", false);
        }
        else if (OnMagma(it->second))
        {
            std::printf("leg %u to %u has a waypoint on magma or slime\n", leg.first, leg.second);
            bad.insert(leg);
        }
    }
    return bad;
}

void TheFixtureSeesTheLake(Survey const& s)
{
    Check("sixteen nodes", s.nodes.size() == 16);
    Check("forty six links", s.links.size() == 46);
    Check("six recorded deaths", s.deaths.size() == 6);
    for (unsigned flags : s.deaths)
        Check("a character that died in the lake lies under magma or slime",
              (flags & (MAGMA | SLIME)) != 0);
}

void NoDoorPlanHasAWaypointOnMagma(Survey const& s)
{
    std::size_t planned = 0;
    std::set<Leg> const legs = DoorPlanLegs(s, planned);
    Check("ten starts are planned", planned == 10);
    Check("no leg of a door plan touches magma", LegsOnMagma(s, legs).empty());
}

void TheTwoLegsThatDoAreNamed(Survey const& s)
{
    std::set<Leg> all;
    for (auto const& entry : s.waypoints)
        all.insert(entry.first);
    Check("245 to 2587 and 245 to 3380 are the legs on magma",
          LegsOnMagma(s, all) == std::set<Leg>{{245, 2587}, {245, 3380}});
}

// A walker that died on the clean road out of the graveyard is planned round it
// for two hours, and the only way round is a leg with one waypoint on magma. The
// footing check refuses the stride into it, so this names the leg and does not
// call it clean. It is also the proof that the check above can fail.
void AfterADeathOnTheCleanRoadTheWayRoundIsNamed(Survey s)
{
    std::vector<DiedOnLeg> died;
    std::time_t const now = 1'000'000;
    RememberDiedOnLeg(died, 245, 1701, now, DiedOnLegLimits{});
    PriceDiedOnLegs(s.links, died, now + 60, DiedOnLegLimits{});
    std::size_t planned = 0;
    std::set<Leg> const legs = DoorPlanLegs(s, planned);
    Check("the leg it died on is not walked again", legs.count({245, 1701}) == 0);
    Check("the way round over 245 to 3380 is named",
          LegsOnMagma(s, legs) == std::set<Leg>{{245, 3380}});
}
}  // namespace

int main()
{
    Survey const s = Load();
    TheFixtureSeesTheLake(s);
    NoDoorPlanHasAWaypointOnMagma(s);
    TheTwoLegsThatDoAreNamed(s);
    AfterADeathOnTheCleanRoadTheWayRoundIsNamed(s);
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
