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
}

int main()
{
    StepLength();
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
