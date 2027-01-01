/*
 * The walkway leg hands a step that lasts the poll and aims a far search at a
 * gate (#1557). See tests/test_walkway_long_step.cpp for the live finding and
 * the replay. This pins the wiring in MoltenCoreWalkwayLeg: the search target
 * comes from WalkwaySearchTargetFor, the step length from WalkwayStepYards, a
 * long step is handed only when the mover's stock path reaches it and its
 * footing and line hold (else the short step is asked the same), and the log
 * names the target and the step length.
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

    std::string const leg = Between(source, "static MoltenCoreWalkwayLegResult MoltenCoreWalkwayLeg(",
                                    "THE WAY ROUND AN OBSTACLE (#316)");
    Check("the walkway leg is found", !leg.empty());

    Check("the search target comes from WalkwaySearchTargetFor",
          Has(leg, "OverseerDecisions::WalkwaySearchTargetFor(bot->GetPositionX(), "
                   "bot->GetPositionY(),"));
    Check("the search aims at that target, not at the aim itself",
          Has(leg, "float const to[3] = {target.y, target.z, target.x};") &&
              !Has(leg, "float const to[3] = {ay, az, ax};"));
    Check("arrival is judged against that target",
          Has(leg, "WalkwayRouteArrives(endAt[2], endAt[0], endAt[1], target.x,"));

    Check("the step length comes from WalkwayStepYards",
          Has(leg, "float stepYards = OverseerDecisions::WalkwayStepYards(points);"));
    Check("the pick uses that length",
          Has(leg, "PickFirstLegWaypoint(\n                points, stepYards,"));
    Check("a long step is checked against the mover's stock path",
          Has(leg, "(!longStep || StockPathWalks(bot, pick.point.x, pick.point.y, pick.point.z))"));
    Check("the footing and wall checks run on whichever step is picked",
          Has(leg, "moverReaches && GroundHolds(bot, pick.point.x, pick.point.y, footing, nullptr,\n"
                   "                                            &pick.point.z);"));
    Check("a long step that fails falls back to the short step, asked the same questions",
          Has(leg, "if (held || !longStep)\n                break;\n            stepYards = W::STEP_YARDS;") &&
              Has(Between(leg, "if (!held)\n        {", "step = WorldPosition("),
                  "return MoltenCoreWalkwayLegResult::Refused;"));
    // A refused straight line is asked again along the ground, and round a bend only
    // where the mover's own path goes there (#2000).
    std::string const again = Between(leg, "if (!held && moverReaches)", "if (held || !longStep)");
    std::string::size_type const straight = again.find("pick.point, false,");
    std::string::size_type const mover =
        again.find("StockPathWalks(bot, pick.point.x, pick.point.y, pick.point.z)) &&");
    std::string::size_type const round = again.find("pick.point, true,");
    Check("the straight line first, then the mover's path, then the bends",
          straight < mover && mover < round && round != std::string::npos);
    std::string::size_type const further = leg.find("WalkwayWalkedStepYards(");
    std::string::size_type const plain = leg.find("if (!held && !longStep && stepYards > plainYards)");
    Check("a step a living walker would not walk goes further, and the plain one is asked after it",
          further < leg.find("pick = OverseerDecisions::PickFirstLegWaypoint(\n                points,") &&
              plain != std::string::npos && plain < leg.find("if (held || !longStep)"));
    Check("a step a living walker takes for reached is said",
          Has(leg, "if (held && !OverseerDecisions::WalkwayStepIsWalked(points, pick.point))") &&
              Has(leg, "has only a step to "));
    std::string const stride =
        Between(source, "static bool WalkwayStrideHolds(", "IS THERE ANY DIRECTION OUT");
    Check("a stride asks the ground and the line from where it starts",
          Has(stride, "from.x, from.y, from.z, to.x, to.y,") &&
              Has(stride, "return walked.holds &&") &&
              Has(stride, "map->isInLineOfSight(from.x, from.y, from.z + eye, to.x, to.y, floor + eye,") &&
              Has(stride, "LINEOFSIGHT_ALL_CHECKS") &&
              Has(stride, "SurfaceAt(bot, x, y, look, out, &lethal)"));
    Check("a stride alone looks for the floor again from two yards over the way",
          Has(stride, "TRAVEL_GROUND_SNAP_YARDS,\n") &&
              Has(stride, "WALKWAY_STRIDE_LOOK_AGAIN_YARDS,") &&
              Has(source, "constexpr float WALKWAY_STRIDE_LOOK_AGAIN_YARDS = 2.0f;") &&
              source.find("WALKWAY_STRIDE_LOOK_AGAIN_YARDS,") ==
                  source.rfind("WALKWAY_STRIDE_LOOK_AGAIN_YARDS,"));
    std::string const beside = Between(stride, "NearAWalkwaySeam(", "};");
    Check("a stride alone looks for a floor beside its line, and beside a sliver only",
          Has(beside, "to.x, to.y, to.z)") && Has(beside, "? WALKWAY_STRIDE_BESIDE_YARDS") &&
              Has(beside, ": 0.f,") && Has(beside, "WALKWAY_STRIDE_BESIDE_AGREE_YARDS,") && Has(beside, "last") &&
              source.find("? WALKWAY_STRIDE_BESIDE_YARDS") ==
                  source.rfind("? WALKWAY_STRIDE_BESIDE_YARDS"));
    Check("the eight-yard step is no longer the only length",
          !Has(leg, "points, W::STEP_YARDS, TRAVEL_FIRST_LEG_STRIDE_YARDS"));

    // What the log lines report is what the leg did: the name comes from the
    // same target the search aims at, and the length printed is the variable the
    // pick was made with (after any fallback to the short step), not a constant.
    Check("the target named is the one the search aims at",
          Has(leg, "char const* const toward = target.gate ? W::GATE_NAME[target.gateIndex] "
                   ": \"Lothos\";"));
    Check("the walking line reports the target and the length the pick used",
          Has(leg, "bot->GetName(), toward, corridorSize, cornerCount, pick.point.x,\n"
                   "                     pick.point.y, footing, stepYards);"));
    Check("the refusal line reports the same target",
          Has(leg, "bot->GetPositionZ(), toward, refused, corridorSize);"));

    std::string const stock = Between(source, "static bool StockPathWalks(",
                                      "THE WALKWAY TO LOTHOS RIFTWAKER (#1573)");
    Check("the stock path check is found", !stock.empty());
    Check("the stock path check asks the core's own path generator",
          Has(stock, "PathGenerator path(bot);") && Has(stock, "GetActualEndPosition()"));
    Check("only a whole navmesh path counts",
          Has(stock, "== static_cast<uint32>(PATHFIND_NORMAL)") &&
              Has(stock, "OverseerDecisions::WalkwayStockPathWalks("));

    // A walker inside the mountain is asked for the walkway before its surveyed
    // route is planned or stepped, and leaves the route only for a walkway it has.
    std::string const route = Between(source, "static WorldPosition RouteLeg(",
                                      "static void ReportCorridorLegPath(");
    std::string::size_type const first = route.find("OverseerDecisions::WalkwayComesBeforeRoute(");
    std::string::size_type const asked = route.find(
        "if (MoltenCoreWalkwayLeg(bot, want, onWalkway) == MoltenCoreWalkwayLegResult::Ready)\n"
        "                return want;");
    std::string::size_type const planned = route.find("PlanRouteOnce(bot, want, state,");
    Check("the walkway is asked before the surveyed route",
          first != std::string::npos && asked != std::string::npos &&
              planned != std::string::npos && first < asked && asked < planned);

    // On the walkway the travel poll also stops the idle roll between two steps,
    // and a step that does not hold is said.
    std::string const arm = Between(source, "bool const onWalkway =", "A CHARACTER IN THE AIR");
    Check("the travel poll tells the gate that he is on the walkway",
          Has(arm, "OverseerDecisions::WalkwayComesBeforeRoute(state.mapId, state.x, state.y, "
                   "state.z,") &&
              Has(arm, "state.flightSince ? state.flightStamp : 0, onWalkway);"));
    Check("the gate hands it to the decision",
          Has(source, "gate->errandOnWalkway = onWalkway;") &&
              Has(source, "_gate->errandOnWalkway))"));
    Check("a walkway step that does not hold is said, with the question that refused it",
          Has(leg, "but its next step to ") && Has(leg, "refusedStep.why, cornerCount);") &&
              Has(leg, "WalkwayHeldStep(bot, points, stepYards, pick, footing, &refusedStep);"));
    Check("the refused search and the refused step have names of their own",
          Has(leg, "char const* const refused =") && !Has(leg, "WalkwayRefusedStep refused;"));

    if (failures == 0)
        std::printf("test_walkway_long_step_source: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
