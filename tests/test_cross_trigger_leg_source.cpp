/*
 * Source contract for the Teldrassil ride-to-stop trigger leg (#1787).
 *
 * The canopy decision and same-map landing boundary are tested as pure
 * decisions in test_cross_trigger_leg.cpp. This pins the adapter wiring: both
 * berth approaches must route a same-map canopy ride through trigger 527
 * before the berth, and the trigger knock may count as crossed only after the
 * member reaches its target.
 */

#include <cstdlib>
#include <initializer_list>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int Fail(char const* what)
{
    std::cerr << "FAIL " << what << "\n";
    return EXIT_FAILURE;
}

std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return {};
    std::size_t const end = text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

bool InOrder(std::string const& text, std::initializer_list<char const*> needles)
{
    std::size_t cursor = 0;
    for (char const* needle : needles)
    {
        cursor = text.find(needle, cursor);
        if (cursor == std::string::npos)
            return false;
        cursor += std::char_traits<char>::length(needle);
    }
    return true;
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    // A cross-map transition remains an immediate success. A same-map hop
    // succeeds only after the packet handler and target-position readback.
    std::string const trigger = Body(text, "bool StepThroughAreaTrigger(");
    if (trigger.empty())
        return Fail("cannot find StepThroughAreaTrigger");
    if (!InOrder(trigger, {"HandleAreaTriggerOpcode(packet)", "bot->GetMapId() != before",
                           "SameMapTriggerLanded(bot->GetPositionX()",
                           "teleport->target_X", "return true;"}))
        return Fail("same-map trigger completion must follow the handler and target readback");

    // The job walk picks trigger 527 as its goal before testing whether it is
    // near the berth: knock when on it, and otherwise send the same near step
    // or far walk the berth gets at the goal chosen.
    std::string const job = Body(text, "void DriveCrossJobWalk(");
    if (job.empty())
        return Fail("cannot find DriveCrossJobWalk");
    if (!InOrder(job, {"if (memo.rideSameMap &&",
                       "RideFirstLegIsCanopyTrigger(p->GetZoneId()",
                       "GetAreaTrigger(527)",
                       "CanopyTriggerLegFor(",
                       "StepThroughAreaTrigger(name, p, \"trigger:527\")",
                       "goalX = trigger->x",
                       "if (nearGoal)",
                       "StepTowardBerth(p, origin, goalX, goalY, goalZ)",
                       "ev.boxX = goalX",
                       "IssueMailWalkLeg(p, ev, true)"}))
        return Fail("the job walk must send trigger 527 through its near step or far walk");

    // The lone crossing first aim is trigger:527 only for a same-map canopy
    // ride. The ordinary at:<map>:... berth aim remains the non-canopy branch.
    std::string const lone = Body(text, "void DriveLoneCrossing(");
    if (lone.empty())
        return Fail("cannot find DriveLoneCrossing");
    if (!InOrder(lone, {"case OverseerDecisions::CrossingAction::Walk:",
                        "DriveCrossJobWalk(p, name, memo, route, boat, why, holdIt, releaseIt)",
                        "if (memo.rideSameMap &&",
                        "RideFirstLegIsCanopyTrigger(p->GetZoneId()",
                        "aimText = \"trigger:527\"",
                        "aim << \"at:\" << origin"}))
        return Fail("the lone crossing must use trigger 527 first and retain the berth fallback");

    std::cout << "Teldrassil trigger leg adapter wiring: all checks passed\n";
    return EXIT_SUCCESS;
}
