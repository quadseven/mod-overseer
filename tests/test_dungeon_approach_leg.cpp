/*
 * A door at the bottom of a ravine is reached by a corridor (mod-overseer#242).
 *
 * This compiles against the pure decision file and nothing from AzerothCore.
 *
 * EVERY COORDINATE BELOW IS MEASURED, off the navmesh tiles the core's own
 * pathfinder reads. The Wailing Caverns staging point is the one the module
 * derives, (-733.71, -2214.91, 16.8179); it and the door sit on map 1 grid
 * 33/36, mmaps/0013336.mmtile. The rim height, 161.93, is the SECOND walkable
 * surface that same tile carries at the staging point's own x and y, and it is
 * the ground the party has stood on twice.
 *
 * The corridor's start, (-705.0, -2045.0, 66.45), is a terrace on the tile
 * NORTH of that one, grid 33/35, mmaps/0013335.mmtile - the corridor crosses
 * the tile boundary, which is why the descent was traced over a block of tiles
 * rather than one. The height is that tile's own lowest walkable surface at
 * that x and y; it carries a second one 45 yards above, so "lowest" is doing
 * work here.
 *
 * The gaps below are those points subtracted, not chosen:
 *
 *   corridor start -> staging point      172.32y out,  49.63y up, 179.32y away
 *   rim over the door -> staging point     0.00y out, 145.11y up, 145.11y away
 *   rim over the door -> corridor start  172.32y out,  95.48y up, 197.00y away
 *   Grug 2026-09-05 18:15 -> staging     497.09y out,  78.87y up, 503.30y away
 *   Grug 2026-09-05 18:15 -> corridor    600.38y out,  29.24y up, 601.10y away
 *
 * The rim being 34 yards NEARER the door than the corridor's start is is the
 * whole reason ApproachLegStep asks the shape and not only the distance.
 */

#include "overseer_decisions.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

using OverseerDecisions::ApproachGap;
using OverseerDecisions::ApproachLeg;
using OverseerDecisions::ApproachLegStep;
using OverseerDecisions::ApproachLimits;
using OverseerDecisions::ApproachRoute;
using OverseerDecisions::ApproachRouteState;
using OverseerDecisions::AreaTriggerShape;
using OverseerDecisions::ArrivalReachesTrigger;
using OverseerDecisions::DoorArrivalYards;
using OverseerDecisions::DungeonStagingPoint;
using OverseerDecisions::DungeonStagingStandoffYards;
using OverseerDecisions::PlanStagingCorridor;
using OverseerDecisions::RoutePoint;
using OverseerDecisions::StagingCorridorLimits;
using OverseerDecisions::StagingCorridorPlan;
using OverseerDecisions::StagingCorridorVerdict;
using OverseerDecisions::StagingCorridorVerdictName;
using OverseerDecisions::StagingPoint;

namespace
{

int failures = 0;

// The adapter's own numbers: DUNGEON_BARRIER_RADIUS_YARDS, TRAVEL_STEP_YARDS
// and TRAVEL_STEP_VERTICAL_YARDS, the same triple test_dungeon_approach_shape
// writes down. No new threshold is introduced by this decision.
constexpr ApproachLimits LIMITS{10.f, 60.f, 20.f};

// The corridor's start against the staging point, in three dimensions.
constexpr float CORRIDOR_FROM_DOOR = 179.32f;

char const* Name(ApproachLeg leg)
{
    switch (leg)
    {
        case ApproachLeg::Direct:     return "Direct";
        case ApproachLeg::ToWaypoint: return "ToWaypoint";
    }
    return "?";
}

ApproachGap Gap(float horizontal, float vertical)
{
    ApproachGap gap;
    gap.horizontalYards = horizontal;
    gap.verticalYards = vertical;
    gap.measured = true;
    return gap;
}

ApproachRoute Route(ApproachGap const& toWaypoint, ApproachGap const& toStaging)
{
    ApproachRoute route;
    route.hasWaypoint = true;
    route.leaderToWaypoint = toWaypoint;
    route.leaderToStagingPoint = toStaging;
    route.waypointToStagingYards = CORRIDOR_FROM_DOOR;
    return route;
}

void Check(char const* what, ApproachLeg got, ApproachLeg want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, wanted %s\n", what, Name(got), Name(want));
    ++failures;
}

void CheckBool(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, wanted %s\n", what, got ? "true" : "false",
                want ? "true" : "false");
    ++failures;
}

// THE THREE DOORS THAT ALREADY WORK. Deadmines, Shadowfang Keep and Stockades
// carry no corridor, and a row with no corridor must behave exactly as it did
// before this decision existed - at every distance, including the ones that
// would otherwise be sent down a corridor.
void ADoorWithNoCorridorIsWalkedAtDirectly()
{
    ApproachRouteState state;
    ApproachRoute route;
    route.hasWaypoint = false;
    route.leaderToStagingPoint = Gap(1029.f, 22.f);
    Check("no corridor, 1029y out", ApproachLegStep(state, route, LIMITS),
          ApproachLeg::Direct);

    route.leaderToStagingPoint = Gap(99.f, 88.3f);
    Check("no corridor, on the Deadmines rim",
          ApproachLegStep(state, route, LIMITS), ApproachLeg::Direct);

    route.leaderToStagingPoint = Gap(0.f, 0.f);
    Check("no corridor, at the door", ApproachLegStep(state, route, LIMITS),
          ApproachLeg::Direct);

    CheckBool("and nothing was ever marked passed", state.waypointPassed, false);
}

// THE APPROACH THAT FAILED. Grug's live position at 18:15 on 2026-09-05, and
// the rim the party stood on at 18:03. Both must be sent down the corridor.
void TheWailingApproachGoesDownTheCorridor()
{
    ApproachRouteState fromTheRoad;
    Check("Grug 497y out and 79y up - out on the Barrens",
          ApproachLegStep(fromTheRoad,
                          Route(Gap(600.38f, 29.24f), Gap(497.09f, 78.87f)), LIMITS),
          ApproachLeg::ToWaypoint);
    CheckBool("and he has not passed the corridor", fromTheRoad.waypointPassed, false);

    // The live stall: 97 yards out and 152 above, ninety seconds without
    // getting nearer, which is what #228 closed the run on.
    ApproachRouteState onTheRim;
    Check("the live stall, 97y out and 152y up",
          ApproachLegStep(onTheRim, Route(Gap(190.f, 85.f), Gap(97.f, 152.f)), LIMITS),
          ApproachLeg::ToWaypoint);
    CheckBool("the rim is not the corridor", onTheRim.waypointPassed, false);
}

// THE CASE THE SHAPE GUARD EXISTS FOR, and the reason the distance test alone
// is not enough. The walkable surface directly over the door is 145 yards from
// the staging point in three dimensions; the corridor's start is 179. The rim
// is NEARER, by 34 yards, and it is the one place the corridor must not be
// skipped.
void TheRimIsNearerTheDoorAndStillNotPastTheCorridor()
{
    ApproachRouteState state;
    ApproachRoute const route = Route(Gap(172.32f, 95.48f), Gap(0.f, 145.11f));

    CheckBool("the rim really is nearer the door than the corridor is",
              CORRIDOR_FROM_DOOR > 145.11f, true);
    Check("nought yards out and 145 up is not past the corridor",
          ApproachLegStep(state, route, LIMITS), ApproachLeg::ToWaypoint);
    CheckBool("and it is not marked passed", state.waypointPassed, false);
}

// THE OTHER HALF OF THE SAME TEST. A party that is genuinely below and inside -
// on the ravine floor 75 yards from the door, which is ground a walk covers -
// is past the corridor and must not be sent back up it.
void GroundInsideTheRavineIsPastTheCorridor()
{
    ApproachRouteState state;
    Check("75y out and 21y up on the ravine floor",
          ApproachLegStep(state, Route(Gap(144.87f, -28.15f), Gap(75.04f, 21.48f)),
                          LIMITS),
          ApproachLeg::Direct);
    CheckBool("and the corridor is marked behind him", state.waypointPassed, true);

    ApproachRouteState atTheDoor;
    Check("standing on the staging point itself",
          ApproachLegStep(atTheDoor, Route(Gap(172.32f, -49.63f), Gap(0.f, 0.f)),
                          LIMITS),
          ApproachLeg::Direct);
    CheckBool("and so is that", atTheDoor.waypointPassed, true);
}

// ARRIVING AT THE CORRIDOR ENDS THE LEG, and arriving means arriving in three
// dimensions: the same rule the barrier and the staging watchdog already use.
void ArrivingAtTheCorridorEndsTheLeg()
{
    ApproachRouteState state;
    Check("9y out and 2y up from the corridor's start",
          ApproachLegStep(state, Route(Gap(9.f, 2.f), Gap(170.f, 48.f)), LIMITS),
          ApproachLeg::Direct);
    CheckBool("the leg is done", state.waypointPassed, true);

    // Ten yards out and a hundred and fifty up is the #217 reading that started
    // all of this. It is not an arrival at the corridor either.
    ApproachRouteState above;
    Check("10y out and 150y above the corridor's start",
          ApproachLegStep(above, Route(Gap(10.f, 150.f), Gap(200.f, 190.f)), LIMITS),
          ApproachLeg::ToWaypoint);
    CheckBool("and that is not an arrival", above.waypointPassed, false);
}

// ONCE WALKED, NOT WALKED AGAIN. The descent takes the leader further from the
// corridor's start than he was when he reached it, for most of its length.
void ThePassedCorridorIsNotWalkedTwice()
{
    ApproachRouteState state;
    Check("he reaches it",
          ApproachLegStep(state, Route(Gap(4.f, 1.f), Gap(176.f, 49.f)), LIMITS),
          ApproachLeg::Direct);
    CheckBool("passed", state.waypointPassed, true);

    // Half way down: 120 yards back up the corridor, and on a stretch that
    // reads Overhead of the door. Without the sticky flag this is a U-turn.
    Check("120y back up the corridor, mid-descent",
          ApproachLegStep(state, Route(Gap(120.f, -14.f), Gap(123.f, 43.f)), LIMITS),
          ApproachLeg::Direct);
    CheckBool("still passed", state.waypointPassed, true);
}

// NO READING IS NOT A LEG. A leader on another map, or not found this poll,
// leaves the choice to the poll that can measure - and does not stick.
void AnUnmeasuredLegIsNotJudged()
{
    ApproachRouteState state;
    ApproachRoute const route = Route(ApproachGap{}, Gap(497.09f, 78.87f));
    Check("no reading on the corridor", ApproachLegStep(state, route, LIMITS),
          ApproachLeg::Direct);
    CheckBool("and nothing is decided by it", state.waypointPassed, false);

    // The next poll measures, and the corridor is walked after all.
    Check("the poll after it measures",
          ApproachLegStep(state, Route(Gap(600.38f, 29.24f), Gap(497.09f, 78.87f)),
                          LIMITS),
          ApproachLeg::ToWaypoint);
}

// A CORRIDOR WHOSE LENGTH IS NOT A READING IS NOT A CORRIDOR. Negative is
// ApproachDistance's "no reading" and is refused rather than read through an
// absolute value, the same way TravelEndpointWithinTolerance refuses a negative
// tolerance.
void ACorridorWithNoLengthIsRefused()
{
    ApproachRouteState state;
    ApproachRoute route = Route(Gap(600.38f, 29.24f), Gap(497.09f, 78.87f));
    route.waypointToStagingYards = -1.f;
    Check("a corridor of negative length", ApproachLegStep(state, route, LIMITS),
          ApproachLeg::Direct);
    CheckBool("and it does not stick", state.waypointPassed, false);

    // Zero is a reading and not a refusal: a corridor that starts at the door
    // is a corridor nought yards long, and a leader 497 yards out still walks
    // at it - which is walking at the door, because they are the same place.
    route.waypointToStagingYards = 0.f;
    Check("a corridor at the door is still walked to from 497y out",
          ApproachLegStep(state, route, LIMITS), ApproachLeg::ToWaypoint);

    ApproachRouteState arrived;
    ApproachRoute atIt = Route(Gap(0.f, 0.f), Gap(0.f, 0.f));
    atIt.waypointToStagingYards = 0.f;
    Check("and standing on it ends the leg",
          ApproachLegStep(arrived, atIt, LIMITS), ApproachLeg::Direct);
    CheckBool("passed", arrived.waypointPassed, true);
}

// WITHOUT THE STEP NUMBERS NOTHING IS OVERHEAD, which is ApproachShapeOf's own
// documented degradation. The corridor is then chosen on distance alone, and
// this test pins that it degrades rather than misbehaves: the rim, being nearer
// the door than the corridor, counts as past it. That is the old behaviour, and
// it is the reason the adapter always passes the full limits.
void WithoutStepLimitsTheGuardDegradesToDistance()
{
    constexpr ApproachLimits flat{10.f, 0.f, 0.f};
    ApproachRouteState state;
    Check("the rim, with no step bound to read",
          ApproachLegStep(state, Route(Gap(172.32f, 95.48f), Gap(0.f, 145.11f)), flat),
          ApproachLeg::Direct);
    CheckBool("passed, on distance alone", state.waypointPassed, true);
}


// A FOLLOWER IS WALKED THE SAME WAY THE LEADER IS (#261).
//
// GATHERING walks the leader and the followers follow him. BARRIER is the
// other case: it escorts a member that following did not deliver, and until
// #261 it escorted that member AT THE DOOR with no corridor - the exact defect
// #242 fixed for the leader and left standing for everybody else.
//
// THE NUMBERS ARE THE LIVE ONES. The nearest graveyard to the Wailing Caverns
// door is The Crossroads at (-592.6, -2523.5, 91.8), so every death on this
// approach puts a member 339.32 yards from the door and 74.98 above it. That
// reads Closing, so nothing refuses it, and an escort straight at the door
// from there walks onto the rim and stops: measured on 2026-09-06 at 71 yards
// out and 146 above, which closed the run in BARRIER.
void AResurrectedFollowerIsWalkedToTheCorridorAndNotAtTheDoor()
{
    ApproachRouteState fromTheGraveyard;
    Check("resurrected at the Crossroads graveyard",
          ApproachLegStep(fromTheGraveyard,
                          Route(Gap(491.52f, 25.35f), Gap(339.32f, 74.98f)), LIMITS),
          ApproachLeg::ToWaypoint);
    CheckBool("and the corridor is still ahead of him",
              fromTheGraveyard.waypointPassed, false);

    // Where escorting him at the door actually put him, on the night this was
    // measured. He must be turned round rather than left there.
    ApproachRouteState onTheRim;
    Check("a follower stopped on the rim at 71y out and 146y up",
          ApproachLegStep(onTheRim, Route(Gap(116.41f, 98.87f), Gap(71.f, 146.f)),
                          LIMITS),
          ApproachLeg::ToWaypoint);
    CheckBool("the rim is not past the corridor", onTheRim.waypointPassed, false);
}

// AND A FOLLOWER THAT IS ALREADY THERE IS LEFT ALONE. The barrier opens at ten
// yards, so a member inside it must not be handed a corridor to walk.
void AFollowerAtTheDoorIsNotSentBackUpTheCorridor()
{
    ApproachRouteState state;
    Check("a follower 4y from the staging point",
          ApproachLegStep(state, Route(Gap(174.f, -50.f), Gap(4.f, 1.f)), LIMITS),
          ApproachLeg::Direct);
    CheckBool("passed", state.waypointPassed, true);
}

// WHAT THIS RULE CANNOT DO, PINNED SO NOBODY LATER BELIEVES IT CAN.
//
// On 2026-09-06 four members stalled at (-605.64, -2106.66, 44.97), which is
// 167.69 yards from the door and 28.15 above it. That is Closing, and it is
// 170.04 yards from the door against the corridor's 179.32, so this function
// says Direct: the corridor is behind them. It is the right answer for the
// place and the wrong answer for those four, because they were not on the ramp
// at all - they were in a pocket beside it with no navmesh under their feet,
// 11.3 yards in three dimensions from ground that IS genuinely past the
// corridor and 8.3 yards below it.
//
// No distance can separate those two places, and this test exists to say so
// rather than to invite a fudge factor that would send everybody on the lower
// ramp back up it. Telling them apart needs the navmesh, which these two files
// may not reach; see the issue.
void APocketBesideTheRampReadsAsPastTheCorridor()
{
    ApproachRouteState inThePocket;
    Check("the measured stall at 167.69y out and 28.15y up",
          ApproachLegStep(inThePocket, Route(Gap(116.94f, -21.48f), Gap(167.69f, 28.15f)),
                          LIMITS),
          ApproachLeg::Direct);
    CheckBool("and it is recorded as passed", inThePocket.waypointPassed, true);

    // Eleven yards away, on the ramp proper, the same answer is correct - which
    // is the whole point.
    ApproachRouteState onTheRamp;
    Check("11y away on the ramp, the same verdict is right",
          ApproachLegStep(onTheRamp, Route(Gap(117.f, -13.f), Gap(170.f, 36.5f)), LIMITS),
          ApproachLeg::Direct);
    CheckBool("passed", onTheRamp.waypointPassed, true);
}

// ------------------------------------------------ the Blackrock Mountain walk
//
// THE WALK FROM THE MOUNTAIN GRAVEYARD TO THE BLACKROCK DEPTHS DOOR (#1474). A
// member released at the graveyard stalled about 350 yards short of the door
// on its walk back (#1472). The walk back aims at areatrigger 1466's own x and
// y, and the `blackrock-depths` row now carries the corridor the survey tool
// measured from the graveyard to that point.
//
// THE FIXTURE IS THE PORTAL TABLE ITSELF, read out of src/mod_overseer.cpp as
// test_ragefire_corridor does, so the row cannot drift from these checks. Run
// from the repo root, as scripts/check-locally.sh does.

// areatrigger 1466, Blackrock Depths Entrance, a sphere on map 0.
AreaTriggerShape BrdDoor()
{
    AreaTriggerShape shape;
    shape.x = -7176.63f;
    shape.y = -937.667f;
    shape.z = 170.206f;
    shape.radius = 13.f;
    return shape;
}
// areatrigger_teleport 1466 lands on map 230 here.
constexpr float BRD_LAND_X = 456.929f;
constexpr float BRD_LAND_Y = 34.0923f;
constexpr float BRD_LAND_Z = -68.0896f;
// The Blackrock Mountain graveyard, where the member of #1472 was released.
constexpr float GRAVE_X = -7296.9f;
constexpr float GRAVE_Y = -1091.6f;

std::string SourceText()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::stringstream text;
    text << source.rdbuf();
    return text.str();
}

// A `constexpr float NAME = ...;` of src/mod_overseer.cpp, followed through
// one name if it is defined as another constant. Negative if absent.
float ReadSourceConstant(std::string const& all, std::string const& name, int depth = 0)
{
    std::smatch match;
    std::regex const byName("constexpr float " + name + R"( = ([A-Za-z0-9_.]+?)f?;)");
    if (!std::regex_search(all, match, byName))
        return -1.f;
    std::string const value = match[1].str();
    if (std::isdigit(static_cast<unsigned char>(value[0])))
        return std::strtof(value.c_str(), nullptr);
    return depth < 2 ? ReadSourceConstant(all, value, depth + 1) : -1.f;
}

// The row from `{"blackrock-depths",` to the brace that closes it, comments
// stripped: three floats for the approach start, three per corridor point,
// three for the home.
std::vector<RoutePoint> ReadBrdCorridor(std::string const& all, bool& found)
{
    std::vector<RoutePoint> corridor;
    std::size_t const start = all.find("{\"blackrock-depths\", 0, 1466, 230, 1472,");
    found = start != std::string::npos;
    if (!found)
        return corridor;

    std::string body;
    int depth = 0;
    for (std::size_t i = start; i < all.size(); ++i)
    {
        if (all.compare(i, 2, "//") == 0)
        {
            i = all.find('\n', i);
            if (i == std::string::npos)
                break;
            continue;
        }
        char const c = all[i];
        body.push_back(c);
        if (c == '{')
            ++depth;
        else if (c == '}' && --depth == 0)
            break;
    }

    std::regex const number(R"((-?\d+\.\d*)f)");
    std::vector<float> values;
    for (auto it = std::sregex_iterator(body.begin(), body.end(), number);
         it != std::sregex_iterator(); ++it)
        values.push_back(std::strtof((*it)[1].str().c_str(), nullptr));
    if (values.size() < 6 || values.size() % 3 != 0)
        return corridor;
    for (std::size_t i = 3; i + 3 < values.size(); i += 3)
        corridor.push_back({values[i], values[i + 1], values[i + 2]});
    return corridor;
}

StagingCorridorLimits AdapterCorridorLimits(std::string const& all)
{
    StagingCorridorLimits limits;
    limits.joinYards = ReadSourceConstant(all, "DUNGEON_CORRIDOR_JOIN_YARDS");
    limits.maxLegYards = ReadSourceConstant(all, "TRAVEL_ROUTE_LOOKAHEAD_YARDS");
    limits.distantJoinAtEntry = true;
    return limits;
}

void CheckTrue(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

// The walk back from the graveyard, decided on the corridor it is handed.
StagingCorridorPlan GraveyardWalk(std::vector<RoutePoint> const& corridor,
                                  StagingCorridorLimits const& limits)
{
    AreaTriggerShape const door = BrdDoor();
    return PlanStagingCorridor(corridor, door.x, door.y, GRAVE_X, GRAVE_Y, limits);
}

// A MEMBER RELEASED AT THE GRAVEYARD WALKS THE MEASURED CORRIDOR TO THE DOOR.
// It joins at the graveyard, walks every point, and the last one is inside the
// arrival tolerance the walk back is given (DoorArrivalYards on the module's
// TRAVEL_ARRIVED_POSITION_YARDS), which itself reaches the trigger.
void TheGraveyardWalkReachesTheBrdDoor()
{
    std::string const all = SourceText();
    bool found = false;
    std::vector<RoutePoint> const corridor = ReadBrdCorridor(all, found);
    CheckTrue("the blackrock-depths row is in the portal table", found);
    CheckTrue("and it carries a measured corridor", corridor.size() >= 2);
    if (corridor.size() < 2)
        return;

    StagingCorridorLimits const limits = AdapterCorridorLimits(all);
    CheckTrue("the adapter's join radius is read", limits.joinYards > 0.f);
    CheckTrue("the adapter's lookahead is read", limits.maxLegYards > 0.f);

    StagingCorridorPlan const plan = GraveyardWalk(corridor, limits);
    if (plan.verdict != StagingCorridorVerdict::Joined)
    {
        std::printf("FAIL the graveyard walk joins the corridor: got %s\n",
                    StagingCorridorVerdictName(plan.verdict));
        ++failures;
    }
    CheckTrue("it joins at the graveyard, the corridor's first point", plan.joinIndex == 0);
    CheckTrue("it walks toward the door, not back up", !plan.reversed);
    CheckTrue("every point is walked", plan.route.size() == corridor.size());
    if (plan.route.empty())
        return;

    AreaTriggerShape const door = BrdDoor();
    float const arrive = DoorArrivalYards(
        ReadSourceConstant(all, "TRAVEL_ARRIVED_POSITION_YARDS"), door);
    CheckTrue("the walk's arrival tolerance reaches the trigger",
              ArrivalReachesTrigger(arrive, door));
    RoutePoint const& end = plan.route.back();
    float const short_of_door = std::hypot(end.x - door.x, end.y - door.y);
    if (!(short_of_door <= arrive))
    {
        std::printf("FAIL the walk ends %.2f yards from the door, outside %.2f\n",
                    short_of_door, arrive);
        ++failures;
    }
    for (std::size_t i = 0; i + 1 < plan.route.size(); ++i)
    {
        float const leg = std::hypot(plan.route[i + 1].x - plan.route[i].x,
                                     plan.route[i + 1].y - plan.route[i].y);
        if (!(leg > 0.f))
        {
            std::printf("FAIL corridor point %zu repeats the point before it\n", i + 1);
            ++failures;
        }
    }
}

// AND WITHOUT IT THE WALK HAS NOTHING TO WALK. The same decision on the row as
// it was before #1474 is no corridor, which is the walk straight at the door
// that stalled 350 yards short; the hearthstone fallback is all that is left.
void WithoutTheCorridorTheGraveyardWalkHasNoRoute()
{
    std::string const all = SourceText();
    StagingCorridorPlan const plan = GraveyardWalk({}, AdapterCorridorLimits(all));
    CheckTrue("no corridor is no corridor",
              plan.verdict == StagingCorridorVerdict::NoCorridor);
    CheckTrue("and no route", plan.route.empty());
}

// THE STAGING WALK IS NOT HANDED THIS CORRIDOR. The derived staging point
// stands past the trigger, further from every corridor point than a corridor
// claims an aim, so the party's approach is decided as it was before.
void TheBrdStagingWalkIsNotChanged()
{
    std::string const all = SourceText();
    bool found = false;
    std::vector<RoutePoint> const corridor = ReadBrdCorridor(all, found);
    if (corridor.empty())
        return;
    AreaTriggerShape const door = BrdDoor();
    StagingPoint const stage = DungeonStagingPoint(
        door.x, door.y, BRD_LAND_X, BRD_LAND_Y, BRD_LAND_Z,
        DungeonStagingStandoffYards(door, 20.f, 10.f));
    StagingCorridorPlan const plan = PlanStagingCorridor(
        corridor, stage.x, stage.y, GRAVE_X, GRAVE_Y, AdapterCorridorLimits(all));
    CheckTrue("the staging aim is not this corridor's",
              plan.verdict == StagingCorridorVerdict::NotThisAim);
}

}  // namespace

int main()
{
    ADoorWithNoCorridorIsWalkedAtDirectly();
    TheWailingApproachGoesDownTheCorridor();
    TheRimIsNearerTheDoorAndStillNotPastTheCorridor();
    GroundInsideTheRavineIsPastTheCorridor();
    ArrivingAtTheCorridorEndsTheLeg();
    ThePassedCorridorIsNotWalkedTwice();
    AnUnmeasuredLegIsNotJudged();
    ACorridorWithNoLengthIsRefused();
    WithoutStepLimitsTheGuardDegradesToDistance();
    AResurrectedFollowerIsWalkedToTheCorridorAndNotAtTheDoor();
    AFollowerAtTheDoorIsNotSentBackUpTheCorridor();
    APocketBesideTheRampReadsAsPastTheCorridor();
    TheGraveyardWalkReachesTheBrdDoor();
    WithoutTheCorridorTheGraveyardWalkHasNoRoute();
    TheBrdStagingWalkIsNotChanged();
    if (!failures)
        std::printf("the way in is a corridor, not a bearing: the approach leg holds\n");
    return failures ? 1 : 0;
}
