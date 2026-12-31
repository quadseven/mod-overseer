/*
 * A family run's own walk inside its dungeon goes by direct steps.
 *
 * The run pauses the dungeon brain for a walk to a corpse, a shrine or a chest.
 * A paused brain mutes `new rpg`, which is what walks an escort's aim, so an
 * escort inside such a walk moves nobody the brain mutes. The guild run steps
 * its members directly and is not touched by that; the family run does the same.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else, and reads
 * src/mod_overseer.cpp to pin the wiring (run from the repo root).
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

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

std::string Body(std::string const& source, std::string const& start)
{
    std::size_t const at = source.find(start);
    if (at == std::string::npos)
        return std::string();
    std::size_t const end = source.find("\n    }\n", at);
    return end == std::string::npos ? std::string() : source.substr(at, end - at);
}

}  // namespace

int main()
{
    RunInsideStepFacts stands;
    stands.yards = 120.f;
    Check("a standing member far off is given a step", RunInsideStepDue(stands));
    RunInsideStepFacts f = stands;
    f.partyFights = true;
    Check("nobody walks on while a member fights", !RunInsideStepDue(f));
    f = stands;
    f.moving = true;
    Check("a member on its way is left to walk", !RunInsideStepDue(f));
    f = stands;
    f.heldStill = true;
    Check("a held member is not walked", !RunInsideStepDue(f));
    f = stands;
    f.yards = RUN_INSIDE_STEP_ARRIVED_YARDS;
    Check("a member that has arrived stands", !RunInsideStepDue(f));
    f.yards = RUN_INSIDE_STEP_ARRIVED_YARDS + 0.5f;
    Check("a member just short of it steps on", RunInsideStepDue(f));

    std::ifstream file("src/mod_overseer.cpp");
    Check("src/mod_overseer.cpp is readable (run from the repo root)", file.good());
    std::string const source((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());
    std::string const step = Body(source, "    void StepInsideOnFoot(");
    std::size_t const asks = step.find("OverseerDecisions::RunInsideStepDue(facts)");
    std::size_t const ground = step.find("GroundedStep(member,");
    std::size_t const walks = step.find("->MovePoint(");
    Check("the step asks the decision, then the ground, then walks",
          asks != std::string::npos && ground != std::string::npos && walks != std::string::npos &&
              asks < ground && ground < walks);
    std::size_t const refused = step.find("is refused a step inside map");
    Check("a refused step is said, once, before the walk",
          refused != std::string::npos && ground < refused && refused < walks &&
              step.find("if (_insideStepRefused.insert(name).second)") != std::string::npos);
    Check("the step knows both holds",
          step.find("HeldStill(name) || HeldAfterRevival(name)") != std::string::npos);
    for (char const* walk :
         {"    bool StepBrdIronfel(", "    bool StepBrdShrine(", "    bool StepBrdCoreFragment("})
    {
        std::string const body = Body(source, walk);
        Check(walk, body.find("StepInsideOnFoot(member,") != std::string::npos &&
                        body.find("EscortToward(") == std::string::npos);
    }

    std::string const sitOut = Body(source, "    void DriveSittingOutLeave()");
    std::size_t const escort = sitOut.find("\"SIT-OUT\", EscortPurpose::LeaveInstance);");
    std::size_t const muted = sitOut.find("if (GroupedInside(out))");
    std::size_t const steps = sitOut.find("StepInsideOnFoot(out, door->x, door->y, door->z,");
    Check("a member sitting out steps to the exit while its group is in there",
          escort != std::string::npos && muted != std::string::npos && steps != std::string::npos &&
              escort < muted && muted < steps);

    if (failures)
    {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("run inside step: all checks passed\n");
    return 0;
}
