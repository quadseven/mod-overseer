/*
 * The walkway step lasts the poll, and a far search aims at a gate (#1557).
 *
 * Live after the node pool fix (2026-11-30, two hours): no Molten Core raid
 * entered. Walkers handed eight-yard walkway steps did not follow them. One
 * walked 500 yards west into Burning Steppes while every step it was handed
 * pointed east; seats climbed onto ledges the navmesh does not join to Lothos
 * (a corridor of 17 or 22 polygons, the same with every flag admitted), and
 * from far away the search ran out of nodes (171 polygons from Burning
 * Steppes, 251 from Searing Gorge).
 *
 * Replayed over the shipped v20 tiles (63 tiles around the mountain), every
 * logged step and corridor pointed the right way, and stepping the leg's own
 * answer poll after poll arrived at Lothos from each live position. So the
 * walkers were not following the steps: an eight-yard step is walked in about a
 * second, a walker is re-aimed once a run poll (five seconds), and an aim at a
 * place ends in an idle that the bot's own wander turns into a random errand.
 *
 * This pins the step length (long; short near a sliver; never cutting a bend
 * the mover's straight line would cross) and the search
 * target (Lothos within reach, the nearer gate beyond it), with the live
 * corners and positions.
 */

#include "overseer_decisions.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace W = OverseerDecisions::MoltenCoreWalkway;
using OverseerDecisions::MailWalkPoint;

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

float Planar(float ax, float ay, float bx, float by)
{
    return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
}

void StepLength()
{
    using OverseerDecisions::WalkwayStepYards;

    // Run speed is seven yards a second and a run poll five seconds.
    Check("a long step outlasts one run poll at run speed", W::LONG_STEP_YARDS >= 35.f);
    Check("the short step is still eight yards", W::STEP_YARDS == 8.f);

    // Corners from the replay at the Burning Steppes gate, where the live walker
    // was handed an eight-yard step and walked west.
    std::vector<MailWalkPoint> const gate = {{-7703.4f, -1089.7f, 217.8f},
                                             {-7701.3f, -1088.0f, 217.8f},
                                             {-7652.5f, -1045.3f, 228.0f},
                                             {-7637.3f, -1035.5f, 232.8f}};
    Check("away from the slivers the step is long",
          WalkwayStepYards(gate) == W::LONG_STEP_YARDS);

    // The descent, far above the lake: the ramp passes over the slivers' x and
    // y, sixty yards up, and is not near them.
    std::vector<MailWalkPoint> const above = {{-7540.f, -1080.f, 245.f},
                                              {-7530.f, -1062.f, 245.f},
                                              {-7520.f, -1040.f, 245.f}};
    Check("a ramp above a sliver is not near it", WalkwayStepYards(above) == W::LONG_STEP_YARDS);

    // On the walkway, starting beside the first sliver.
    std::vector<MailWalkPoint> const onSeam = {{-7536.3f, -1071.5f, 182.4f},
                                               {-7533.1f, -1070.0f, 181.1f},
                                               {-7523.5f, -1052.4f, 181.1f}};
    Check("beside a sliver the step is short", WalkwayStepYards(onSeam) == W::STEP_YARDS);

    // Straight north along x = -7533.7 at the sliver's own height, from
    // y = -1113.9 to the first sliver's centre at y = -1071.4: 42.5 yards. The
    // guard ring is 12 yards round that centre, so the route enters it 42.5 - 12
    // = 30.5 yards along. The route is read a yard at a time and the step ends
    // at the last reading outside the ring: at 30 yards the centre is 12.5 yards
    // off (outside), at 31 it is 11.5 (inside). So the step is 30 yards.
    std::vector<MailWalkPoint> const approach = {{-7533.7f, -1113.9f, 181.3f},
                                                 {-7533.7f, -1071.4f, 181.3f}};
    float const cut = WalkwayStepYards(approach);
    Check("the step stops at the last yard before the sliver's guard ring (30)",
          std::fabs(cut - 30.f) < 0.01f);
    Check("and that is shorter than a long step", cut < W::LONG_STEP_YARDS);

    // Four yards short of the guard ring: never below the short step.
    std::vector<MailWalkPoint> const close = {{-7533.7f, -1087.4f, 181.3f},
                                              {-7533.7f, -1071.4f, 181.3f}};
    Check("a sliver a few yards on keeps the short step",
          WalkwayStepYards(close) == W::STEP_YARDS);

    // A spiral ramp: twelve yards on, then the route turns back on itself. A
    // straight line past that corner would cross the open middle.
    std::vector<MailWalkPoint> const hairpin = {{-7600.f, -1130.f, 250.f},
                                                {-7588.f, -1130.f, 248.f},
                                                {-7588.f, -1110.f, 244.f},
                                                {-7620.f, -1110.f, 240.f}};
    float const bend = WalkwayStepYards(hairpin);
    Check("a step does not cut a bend: it ends a few yards past the corner",
          bend >= 12.f && bend <= 16.f);
    // A gentle bend is not cut: the corners stay within STRAIGHT_CUT_YARDS.
    std::vector<MailWalkPoint> const gentle = {{-7700.f, -1090.f, 218.f},
                                               {-7680.f, -1090.5f, 218.5f},
                                               {-7640.f, -1091.5f, 219.5f}};
    Check("a gentle bend keeps the long step", WalkwayStepYards(gentle) == W::LONG_STEP_YARDS);
    // A hairpin four yards from the feet: never below the short step.
    std::vector<MailWalkPoint> const atFeet = {{-7600.f, -1130.f, 250.f},
                                               {-7596.f, -1130.f, 250.f},
                                               {-7596.f, -1124.f, 250.f},
                                               {-7620.f, -1124.f, 250.f}};
    Check("a hairpin at the feet keeps the short step",
          WalkwayStepYards(atFeet) == W::STEP_YARDS);

    Check("no route is a short step", WalkwayStepYards({}) == W::STEP_YARDS);
    std::vector<MailWalkPoint> const broken = {{-7703.4f, -1089.7f, 217.8f},
                                               {NAN, -1088.f, 217.8f}};
    Check("a broken corner is a short step", WalkwayStepYards(broken) == W::STEP_YARDS);
}

void SearchTarget()
{
    using OverseerDecisions::WalkwaySearchTargetFor;
    float const ax = -7508.3f;
    float const ay = -1039.7f;
    float const az = 180.9f;

    // Every gate is inside the reach, so a walker at a gate searches for Lothos.
    for (unsigned i = 0; i < W::GATE_COUNT; ++i)
        Check("a gate is inside the reach",
              Planar(W::GATE_X[i], W::GATE_Y[i], W::LOTHOS_X, W::LOTHOS_Y) <
                  W::SEARCH_REACH_YARDS);

    // The live walker at the Burning Steppes gate, 201 yards out.
    auto t = WalkwaySearchTargetFor(-7703.4f, -1089.7f, ax, ay, az);
    Check("inside the reach the search aims at the aim", !t.gate && t.x == ax && t.y == ay &&
                                                              t.z == az);

    // Grug far west in Burning Steppes, out of nodes at 171 polygons live.
    t = WalkwaySearchTargetFor(-8226.0f, -1203.2f, ax, ay, az);
    Check("from Burning Steppes the search aims at its gate", t.gate && t.gateIndex == 0 &&
                                                                  t.x == W::GATE_X[0]);

    // Oz after a hearth in Searing Gorge, out of nodes at 251 polygons live.
    t = WalkwaySearchTargetFor(-6655.2f, -2157.2f, ax, ay, az);
    Check("from Searing Gorge the search aims at its gate", t.gate && t.gateIndex == 1 &&
                                                                t.z == W::GATE_Z[1]);

    // Zork on the way in, out of nodes at 143 polygons live.
    t = WalkwaySearchTargetFor(-7362.5f, -1586.1f, ax, ay, az);
    Check("from the south-east the nearer gate is Searing Gorge's", t.gate && t.gateIndex == 1);

    t = WalkwaySearchTargetFor(NAN, -1203.2f, ax, ay, az);
    Check("an unknown position aims at the aim", !t.gate && t.x == ax);
}

void BeforeTheRoute()
{
    using OverseerDecisions::WalkwayComesBeforeRoute;
    float const ax = -7509.3f, ay = -1050.7f, az = 182.7f;
    Check("a walker on the ring above him asks the walkway first",
          WalkwayComesBeforeRoute(W::MAP_ID, ax, ay, az, -7528.f, -1289.f));
    Check("so does one at the Searing Gorge gate",
          WalkwayComesBeforeRoute(W::MAP_ID, ax, ay, az, W::GATE_X[1], W::GATE_Y[1]));
    Check("outside the mountain the surveyed route leads",
          !WalkwayComesBeforeRoute(W::MAP_ID, ax, ay, az, -7016.f, -1086.f));
    Check("the Blackrock Depths door keeps its corridor",
          !WalkwayComesBeforeRoute(W::MAP_ID, -7179.f, -921.f, 165.f, -7528.f, -1289.f));
    Check("another map has no walkway",
          !WalkwayComesBeforeRoute(1, ax, ay, az, -7528.f, -1289.f));
    Check("an unknown position does not ask",
          !WalkwayComesBeforeRoute(W::MAP_ID, ax, ay, az, NAN, -1289.f));
}

void StockPath()
{
    using OverseerDecisions::WalkwayStockPathWalks;
    Check("a whole stock path that ends on the step walks",
          WalkwayStockPathWalks(true, -7697.f, -1084.f, 218.5f, -7697.3f, -1084.5f, 218.7f));
    Check("a partial or shortcut stock path does not",
          !WalkwayStockPathWalks(false, -7697.f, -1084.f, 218.5f, -7697.3f, -1084.5f, 218.7f));
    Check("a stock path that ends on another level does not",
          !WalkwayStockPathWalks(true, -7697.f, -1084.f, 240.f, -7697.3f, -1084.5f, 218.7f));
    Check("a stock path that ends short does not",
          !WalkwayStockPathWalks(true, -7690.f, -1080.f, 218.f, -7697.3f, -1084.5f, 218.7f));
}

// A step past a bend goes through what the bend goes round (#2000). The corners, the
// posts and the feet are the way's and the map's own over the Molten Core door; a post is
// the edge the line meets, seen from above.
struct Edge
{
    float ax, ay, bx, by;
};

bool Crosses(MailWalkPoint const& from, MailWalkPoint const& to, Edge const& e)
{
    auto const side = [](float ax, float ay, float bx, float by, float x, float y)
    { return (bx - ax) * (y - ay) - (by - ay) * (x - ax); };
    return side(from.x, from.y, to.x, to.y, e.ax, e.ay) *
                   side(from.x, from.y, to.x, to.y, e.bx, e.by) < 0.f &&
           side(e.ax, e.ay, e.bx, e.by, from.x, from.y) *
                   side(e.ax, e.ay, e.bx, e.by, to.x, to.y) < 0.f;
}

// The eight-yard step from `way.front()`, asked in strides against `walls`.
bool HoldsAlong(std::vector<MailWalkPoint> const& way, std::vector<Edge> const& walls,
                bool roundBends, MailWalkPoint& to, float* longest = nullptr)
{
    to = OverseerDecisions::PickFirstLegWaypoint(way, W::STEP_YARDS, 5.f, 10.f).point;
    float footing = 0.f;
    bool const holds = OverseerDecisions::WalkwayStepHoldsAlong(
        way, W::STEP_YARDS, to, roundBends, footing,
        [&](MailWalkPoint const& a, MailWalkPoint const& b, bool, float& floor)
        {
            if (longest)
                *longest = std::fmax(*longest, Planar(a.x, a.y, b.x, b.y));
            floor = b.z - 0.25f;
            for (Edge const& wall : walls)
                if (Crosses(a, b, wall))
                    return false;
            return true;
        });
    Check("the footing is the floor under the step's end",
          !holds || std::fabs(footing - (to.z - 0.25f)) < 0.01f);
    return holds;
}

void AStepThatIsWalked()
{
    using OverseerDecisions::WalkwayWalkedStepYards;
    auto const endOf = [](std::vector<MailWalkPoint> const& way, float yards)
    {
        auto const to = OverseerDecisions::PickFirstLegWaypoint(way, yards, 5.f, 10.f).point;
        return Planar(way.front().x, way.front().y, to.x, to.y);
    };
    std::vector<MailWalkPoint> const straight = {{0.f, 0.f, 0.f}, {30.f, 0.f, 0.f}};
    Check("a straight step keeps its length",
          WalkwayWalkedStepYards(straight, 8.f, 5.f, 10.f) == 8.f &&
              WalkwayWalkedStepYards(straight, 23.f, 5.f, 10.f) == 23.f);
    // Four yards out, a sharp bend, and back beside the feet.
    std::vector<MailWalkPoint> const bend = {
        {0.f, 0.f, 0.f}, {4.f, 0.f, 0.f}, {2.f, 20.f, 0.f}};
    float const yards = WalkwayWalkedStepYards(bend, 8.f, 5.f, 10.f);
    Check("a step round a sharp bend would end within a living walker's reach",
          endOf(bend, 8.f) < 7.f);
    Check("so it goes further, no more than it must",
          yards > 8.f && endOf(bend, yards) >= OverseerDecisions::WALKED_STEP_YARDS &&
              endOf(bend, yards - 0.5f) < OverseerDecisions::WALKED_STEP_YARDS);
    std::vector<MailWalkPoint> const home = {{0.f, 0.f, 0.f}, {3.f, 0.f, 0.f}};
    Check("the end of the way is a step", WalkwayWalkedStepYards(home, 8.f, 5.f, 10.f) == 8.f);
    Check("no way changes nothing", WalkwayWalkedStepYards({}, 8.f, 5.f, 10.f) == 8.f);

    using OverseerDecisions::WalkwayStepIsWalked;
    Check("a step eight yards off is walked, one of six is not",
          WalkwayStepIsWalked(straight, {8.f, 0.f, 0.f}) &&
              !WalkwayStepIsWalked(straight, {6.f, 0.f, 0.f}));
    Check("the end of the way is, however near", WalkwayStepIsWalked(home, {3.f, 0.f, 0.f}));

    // The same bend with a sliver of the walkway behind it: the step stays short.
    float const sx = W::SEAM_X[0];
    float const sy = W::SEAM_Y[0];
    float const sz = W::SEAM_Z[0];
    std::vector<MailWalkPoint> const beside = {
        {sx + 2.f, sy - 16.f, sz}, {sx + 6.f, sy - 16.f, sz}, {sx + 2.f, sy, sz}};
    Check("a further end near a sliver is not taken",
          endOf(beside, 8.f) < OverseerDecisions::WALKED_STEP_YARDS &&
              WalkwayWalkedStepYards(beside, 8.f, 5.f, 10.f) == 8.f);
}

void StepRoundAPost()
{
    // The post on the ramp: its near edge runs along x -7610.55 from y -1022.6 on.
    std::vector<Edge> const post = {{-7610.57f, -1022.6f, -7610.51f, -1025.7f},
                                    {-7610.57f, -1022.6f, -7607.6f, -1024.1f}};
    MailWalkPoint const bend{-7610.93f, -1021.87f, 240.02f};
    MailWalkPoint const after{-7574.93f, -1021.87f, 249.08f};
    MailWalkPoint to;
    float longest = 0.f;
    for (MailWalkPoint const& feet :
         {MailWalkPoint{-7613.2f, -1023.0f, 239.2f}, MailWalkPoint{-7614.0f, -1023.4f, 239.0f},
          MailWalkPoint{-7615.6f, -1024.3f, 238.5f}})
    {
        std::vector<MailWalkPoint> const way = {feet, bend, after};
        Check("the straight line goes through the post", !HoldsAlong(way, post, false, to));
        Check("round the bend the step holds", HoldsAlong(way, post, true, to, &longest));
        Check("and it is still a whole step, past the post",
              Planar(feet.x, feet.y, to.x, to.y) > 7.5f && to.x > -7608.5f);
    }
    Check("no stride is longer than two yards",
          longest > 1.f && longest <= OverseerDecisions::WALKWAY_STRIDE_YARDS + 0.01f);

    // The bend at the Burning Steppes gate, after four yards.
    std::vector<Edge> const corner = {{-7752.67f, -1115.85f, -7753.03f, -1112.8f}};
    std::vector<MailWalkPoint> const gate = {{-7756.1f, -1117.5f, 215.15f},
                                             {-7752.27f, -1116.53f, 215.15f},
                                             {-7744.0f, -1109.33f, 215.42f}};
    Check("the wall's corner stops the straight line", !HoldsAlong(gate, corner, false, to));
    Check("and not the step round it", HoldsAlong(gate, corner, true, to));

    // A real wall across the way is refused both ways, before the bend and after it.
    for (float const x : {-7612.5f, -7608.f})
    {
        std::vector<Edge> const wall = {{x, -1010.f, x, -1035.f}};
        std::vector<MailWalkPoint> const way = {{-7613.2f, -1023.0f, 239.2f}, bend, after};
        Check("a wall across the way holds no step",
              !HoldsAlong(way, wall, false, to) && !HoldsAlong(way, wall, true, to));
    }

    // A hump between the feet and the step's end: the strides go over it on the floor
    // each one found, where one line from end to end would graze it.
    float footing = 0.f;
    float highest = 0.f;
    Check("each stride starts on the floor the last one found",
          OverseerDecisions::WalkwayStepHoldsAlong(
              {{0.f, 0.f, 10.f}, {8.f, 0.f, 10.f}}, 8.f, {8.f, 0.f, 10.f}, false, footing,
              [&](MailWalkPoint const& a, MailWalkPoint const& b, bool, float& floor)
              {
                  highest = std::fmax(highest, a.z);
                  floor = b.x > 1.f && b.x < 7.f ? 11.5f : 10.f;
                  return true;
              }) &&
              highest == 11.5f && footing == 10.f);
    Check("no way holds no step",
          !OverseerDecisions::WalkwayStepHoldsAlong(
              {{0.f, 0.f, 0.f}}, 8.f, {8.f, 0.f, 0.f}, true, footing,
              [](MailWalkPoint const&, MailWalkPoint const&, bool, float&) { return true; }));
}

// A refused step says which question refused it (#2000).
void RefusalWords()
{
    using OverseerDecisions::WalkwayStepRefusal;
    Check("a step that holds says nothing",
          WalkwayStepRefusal(true, true, 8.f, true, 262.f, 262.4f, 5.f).empty());
    Check("no waypoint",
          WalkwayStepRefusal(false, false, 0.f, false, 0.f, 0.f, 5.f) ==
              "drops too steeply at its first stride");
    Check("the ground, with how far it held",
          WalkwayStepRefusal(true, false, 5.33f, false, 262.f, 262.f, 5.f) ==
              "has no safe ground past 5.3 yards");
    Check("the line",
          WalkwayStepRefusal(true, true, 8.f, false, 262.f, 262.f, 5.f) ==
              "has something in the way at eye height");
    Check("the floor's height",
          WalkwayStepRefusal(true, true, 8.f, true, 262.f, 270.5f, 5.f) ==
              "ends on a floor at z 270.5 where the navmesh says 262.0");
}

// A step along the navmesh under something that hangs overhead (#2000). The heights
// are the map's own on the ring over the Molten Core door: `over` the beam the look
// from above lands on, `floor` the ground under it, `mesh` the navmesh there.
struct Under
{
    char const* what;
    float feet, toX, toMesh;
    float firstOver, firstFloor, lastOver, lastFloor;
};

OverseerDecisions::FootingWalkResult WalkUnder(Under const& at, bool withMesh, bool lava = false)
{
    OverseerDecisions::FootingWalkLimits const limits{4.f, 10.f, 50.f, 8.f};
    OverseerDecisions::FootingWalkMesh const mesh{at.toMesh, 1.f, 5.f};
    return OverseerDecisions::WalkFooting(
        0.f, 0.f, at.feet, at.toX, 0.f, limits,
        [&](float x, float, float from, float& out, bool& lethal)
        {
            // The core looks down from two yards over the height it is given.
            bool const last = x > at.toX * 0.75f;
            float const over = x <= 0.f ? at.feet : last ? at.lastOver : at.firstOver;
            float const floor = x <= 0.f ? at.feet : last ? at.lastFloor : at.firstFloor;
            out = over <= from + 2.f ? over : floor;
            lethal = lava && last && out == floor;
            return true;
        },
        withMesh ? &mesh : nullptr);
}

void UnderABeam()
{
    Under const places[] = {
        {"over the door", 260.8f, 7.94f, 262.30f, 261.44f, 261.44f, 270.31f, 262.09f},
        {"on the south ring", 262.0f, 7.99f, 263.03f, 262.33f, 262.33f, 272.84f, 262.68f},
        {"by the gallery", 259.0f, 7.9f, 258.85f, 270.91f, 258.80f, 270.91f, 258.80f},
        {"at the lower gate", 215.9f, 7.9f, 216.17f, 215.74f, 215.74f, 226.41f, 215.61f},
    };
    for (Under const& at : places)
    {
        Check(at.what, !WalkUnder(at, false).holds);
        auto const found = WalkUnder(at, true);
        Check(at.what, found.holds && std::fabs(found.footing - at.lastFloor) < 0.01f);
        Check(at.what, !WalkUnder(at, true, /*lava=*/true).holds);
    }
    // A real climb of seven yards under a floor is walked as a climb.
    auto const ramp =
        WalkUnder({"", 260.f, 7.9f, 267.f, 263.5f, 263.5f, 274.f, 267.f}, true);
    Check("a climb with a floor above it is climbed", ramp.holds && ramp.footing == 267.f);
    // One too steep to walk is refused at the mesh's own height too.
    Check("a rise past the bound is still refused",
          !WalkUnder({"", 260.f, 7.9f, 269.f, 260.f, 260.f, 269.f, 269.f}, true).holds);
    // A second look that finds nothing changes nothing.
    OverseerDecisions::FootingWalkMesh const mesh{260.f, 1.f, 5.f};
    Check("nothing under the beam refuses as before",
          !OverseerDecisions::WalkFooting(
               0.f, 0.f, 260.f, 7.9f, 0.f, {4.f, 10.f, 50.f, 8.f},
               [](float x, float, float from, float& out, bool& lethal)
               {
                   lethal = false;
                   out = x > 5.f ? 269.f : 260.f;
                   return out <= from + 2.f;
               },
               &mesh)
               .holds);
    // No floor at the mesh's height: the first look stands, and refuses.
    Check("a wall stays a wall",
          !WalkUnder({"", 260.f, 7.9f, 260.f, 260.f, 260.f, 270.f, 252.f}, true).holds);
    // A floor the look from above finds at the mesh's height is taken as before.
    auto const open = WalkUnder({"", 260.f, 7.9f, 262.f, 261.f, 261.f, 262.f, 262.f}, true);
    Check("open ground is as before", open.holds && open.footing == 262.f);
}

// THE TOP OF A WALL IS NOT THE FLOOR BESIDE IT (#2000). Where the way to Lothos goes
// round the end of a wall, the look from above finds the wall's top 4.9 yards over the
// road. That is within the bound of five, so it passed for the floor, and the line of
// sight to it ran into the wall. One stride of two yards, asked as WalkwayStrideHolds
// asks it: `over` is what the look from above finds at the stride's end, `under` what
// lies below it (NO_FLOOR for nothing).
constexpr float NO_FLOOR = -1000.f;
OverseerDecisions::FootingWalkResult StrideBesideAWall(float over, float under, float lookAgain,
                                                       bool lavaUnder = false)
{
    float const fromX = -7574.2f, fromY = -1122.9f, fromZ = 246.5f;
    float const toX = -7573.5f, toY = -1124.7f, toZ = 246.2f;
    float const span = std::hypot(toX - fromX, toY - fromY);
    OverseerDecisions::FootingWalkMesh const mesh{toZ, 1.f, 5.f, lookAgain};
    return OverseerDecisions::WalkFooting(
        fromX, fromY, fromZ, toX, toY, {span * 0.75f, 10.f, 50.f, 8.f},
        [&](float, float y, float from, float& out, bool& lethal)
        {
            // The core looks from the character's height over `from`.
            float const look = from + 2.f;
            lethal = false;
            if (y > -1124.5f)
            {
                out = 246.4f;
                return out <= look;
            }
            if (over <= look)
            {
                out = over;
                return true;
            }
            out = under;
            lethal = lavaUnder;
            return under != NO_FLOOR && under <= look;
        },
        &mesh);
}

void BesideAWall()
{
    auto const before = StrideBesideAWall(251.1f, 246.2f, 0.f);
    Check("without the nearer look the wall's top passes for the floor",
          before.holds && before.footing == 251.1f);
    auto const now = StrideBesideAWall(251.1f, 246.2f, 2.f);
    Check("looked at again from the way, the road is the floor",
          now.holds && now.footing == 246.2f);
    auto const stair = StrideBesideAWall(250.f, NO_FLOOR, 2.f);
    Check("a floor over the way with none below stays the floor",
          stair.holds && stair.footing == 250.f);
    // 249.4 lies just over where the second look starts, so that look finds the lower one.
    auto const deeper = StrideBesideAWall(249.4f, 242.f, 2.f);
    Check("a floor below that lies further from the way is not taken",
          deeper.holds && deeper.footing == 249.4f);
    auto const low = StrideBesideAWall(248.1f, 246.2f, 2.f);
    Check("a floor 1.9 yards over the way is not asked again",
          low.holds && low.footing == 248.1f);
    Check("lava on the way under it is refused",
          !StrideBesideAWall(251.1f, 246.2f, 2.f, /*lavaUnder=*/true).holds);
}

// THE TIP OF A HOLE THE WAY CUTS OVER (#2000). Before Lothos the line of a stride runs
// over a hole's tip about a yard wide, and the floor is whole half a yard beside it. The
// stride goes along x, so its left is a greater y. `left` and `right` are the floors
// beside the hole, NO_FLOOR for none; twelve yards down lies lava, or with `nothing` no
// surface at all.
OverseerDecisions::FootingWalkResult StrideOverATip(float left, float right, float beside,
                                                    bool lavaBeside = false, bool nothing = false)
{
    OverseerDecisions::FootingWalkMesh const mesh{183.f, 1.f, 5.f, 2.f, beside, 2.f};
    return OverseerDecisions::WalkFooting(
        0.f, 0.f, 183.f, 2.f, 0.f, {1.5f, 10.f, 50.f, 8.f},
        [&](float x, float y, float from, float& out, bool& lethal)
        {
            lethal = false;
            bool const overTheHole = x > 0.5f && x < 1.5f;
            float const floor = !overTheHole ? 183.f : y > 0.3f ? left : y < -0.3f ? right
                                                                                 : NO_FLOOR;
            if (floor != NO_FLOOR && floor <= from + 2.f)
            {
                out = floor;
                lethal = lavaBeside && overTheHole;
                return true;
            }
            out = 171.f;
            lethal = true;
            return !nothing;
        },
        &mesh);
}

// A step of `yards` along x in strides, over a hole from x 3.5 to 4.5 with whole floor to
// its left and lava below, asked as WalkwayHeldStep asks its strides. With `moreLava` the
// floor behind the hole is lava six yards down.
bool StepOverATip(float yards, bool saysWhereItEnds = true, bool moreLava = false)
{
    float footing = 0.f;
    MailWalkPoint const to{yards, 0.f, 183.f};
    return OverseerDecisions::WalkwayStepHoldsAlong(
        {{0.f, 0.f, 183.f}, to}, yards, to, false, footing,
        [&](MailWalkPoint const& a, MailWalkPoint const& b, bool last, float& floor)
        {
            OverseerDecisions::FootingWalkMesh const mesh{
                b.z, 1.f, 5.f, 2.f, 0.5f, 2.f, saysWhereItEnds && last};
            auto const walked = OverseerDecisions::WalkFooting(
                a.x, a.y, a.z, b.x, b.y, {(b.x - a.x) * 0.75f, 10.f, 50.f, 8.f},
                [&](float x, float y, float, float& out, bool& lethal)
                {
                    bool const more = moreLava && x > 4.7f && x < 5.2f;
                    lethal = more || (x > 3.5f && x < 4.5f && y < 0.3f);
                    out = more ? 177.f : lethal ? 171.f : 183.f;
                    return true;
                },
                &mesh);
            floor = walked.footing;
            return walked.holds;
        });
}

void OverATip()
{
    // Eight yards go in strides of 1.6, the third over the hole with its middle. 7.9 go
    // in strides of 1.975, and the second ends over the hole itself.
    Check("a step passes the hole", StepOverATip(8.f));
    Check("and where one of its strides ends over the hole", StepOverATip(7.9f));
    Check("but not on through lava behind it", !StepOverATip(7.9f, true, /*moreLava=*/true));
    Check("a step never ends over the hole", !StepOverATip(4.f) && !StepOverATip(3.9f));
    Check("which is what the last stride is told for", StepOverATip(4.f, false));
    Check("the line over the tip is refused without the look beside",
          !StrideOverATip(183.f, NO_FLOOR, 0.f).holds);
    auto const left = StrideOverATip(183.f, NO_FLOOR, 0.5f);
    Check("a floor half a yard to the left holds it", left.holds && left.footing == 183.f);
    Check("and one to the right", StrideOverATip(NO_FLOOR, 183.f, 0.5f).holds);
    Check("also where nothing at all lies below",
          StrideOverATip(183.f, NO_FLOOR, 0.5f, false, true).holds);
    Check("no floor on either side refuses", !StrideOverATip(NO_FLOOR, NO_FLOOR, 0.5f).holds);
    Check("nor with nothing below",
          !StrideOverATip(NO_FLOOR, NO_FLOOR, 0.5f, false, true).holds);
    Check("lava beside refuses",
          !StrideOverATip(183.f, 183.f, 0.5f, /*lavaBeside=*/true).holds);
    Check("a floor beside three yards lower refuses", !StrideOverATip(180.f, 180.f, 0.5f).holds);
    Check("the hole lies beside the first sliver",
          OverseerDecisions::NearAWalkwaySeam(-7538.6f, -1071.3f, 183.f));
    Check("the wall's corner does not",
          !OverseerDecisions::NearAWalkwaySeam(-7573.5f, -1124.7f, 246.2f));
}
}

int main()
{
    BesideAWall();
    OverATip();
    StepLength();
    AStepThatIsWalked();
    StepRoundAPost();
    RefusalWords();
    UnderABeam();
    SearchTarget();
    BeforeTheRoute();
    StockPath();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
