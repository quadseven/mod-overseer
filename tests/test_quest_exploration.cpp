/*
 * A bot standing in a quest's exploration trigger is credited (wow-overseer#3205,
 * #1856).
 *
 * THE FINDING. The Dead Fields (437) needs Essence of Nightlash and the
 * exploration of area trigger 173. On the dev realm 248 characters held it,
 * 15 of them carrying the essence, and none was ever credited: exploration is
 * credited only by WorldSession::HandleAreaTriggerOpcode, which a game client's
 * CMSG_AREATRIGGER reaches, and a roster character has no client. The realm's
 * other exploration quests read the same (hundreds holding each, one reward
 * between them).
 *
 * THE RULE. The adapter knocks on the trigger for the character, through the
 * same handler, when the character is alive, holds the quest incomplete and
 * not yet explored, stands on the trigger's map within its reach, and the
 * trigger is not a teleport. The handler keeps its own checks.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else. The second
 * half reads src/mod_overseer.cpp as text, because the adapter cannot be
 * compiled without a core.
 */

#include "overseer_decisions.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

using OverseerDecisions::EXPLORATION_KNOCK_SLACK_YARDS;
using OverseerDecisions::ExplorationKnockDue;
using OverseerDecisions::ExplorationKnockFacts;
using OverseerDecisions::TriggerReachYards;

namespace
{

int failures = 0;

void Check(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, wanted %s\n", what, got ? "true" : "false",
                want ? "true" : "false");
    ++failures;
}

bool Has(std::string const& text, char const* needle)
{
    return text.find(needle) != std::string::npos;
}

// The measured case: trigger 173 is a sphere of radius 90 at (1058.1, 1554.7,
// -15); Nightlash stands at (1073.8, 1543.4, 28.7), about 48 yards from its
// centre, so a character that has just killed it is inside.
ExplorationKnockFacts AtNightlash()
{
    ExplorationKnockFacts facts;
    facts.headless = true;
    facts.alive = true;
    facts.incomplete = true;
    facts.sameMap = true;
    facts.reachYards = TriggerReachYards(90.f, 0.f, 0.f, 0.f);
    float const dx = 1073.8f - 1058.11f;
    float const dy = 1543.4f - 1554.68f;
    float const dz = 28.7f - (-15.f);
    facts.yardsFromTrigger = std::sqrt(dx * dx + dy * dy + dz * dz);
    return facts;
}

} // namespace

int main()
{
    // THE REACH.
    Check("a sphere reaches its radius", std::fabs(TriggerReachYards(90.f, 0, 0, 0) - 90.f) < 0.01f,
          true);
    Check("a box reaches half its diagonal",
          std::fabs(TriggerReachYards(0.f, 6.f, 8.f, 0.f) - 5.f) < 0.01f, true);
    Check("a trigger with no size reaches nothing", TriggerReachYards(0, 0, 0, 0) == 0.f, true);

    // THE MEASURED CASE.
    Check("a character beside Nightlash is knocked through trigger 173",
          ExplorationKnockDue(AtNightlash()), true);

    // THE BOT OFF THE ROSTER (#1856). A bot with no client is knocked the same
    // way, and a person at a keyboard, who has a client to send the packet, is not.
    Check("a bot off the roster beside its trigger is knocked", ExplorationKnockDue(AtNightlash()),
          true);

    // EVERY REFUSAL.
    {
        ExplorationKnockFacts f = AtNightlash();
        f.headless = false;
        Check("a character with a client is never knocked", ExplorationKnockDue(f), false);
    }
    {
        ExplorationKnockFacts f = AtNightlash();
        f.explored = true;
        Check("an explored quest is not knocked again", ExplorationKnockDue(f), false);
    }
    {
        ExplorationKnockFacts f = AtNightlash();
        f.alive = false;
        Check("a dead character is not knocked", ExplorationKnockDue(f), false);
    }
    {
        ExplorationKnockFacts f = AtNightlash();
        f.incomplete = false;
        Check("a quest not incomplete is not knocked", ExplorationKnockDue(f), false);
    }
    {
        ExplorationKnockFacts f = AtNightlash();
        f.sameMap = false;
        Check("a character on another map is not knocked", ExplorationKnockDue(f), false);
    }
    {
        ExplorationKnockFacts f = AtNightlash();
        f.teleport = true;
        Check("a teleport trigger is never knocked here", ExplorationKnockDue(f), false);
    }
    {
        ExplorationKnockFacts f = AtNightlash();
        f.yardsFromTrigger = 90.f + EXPLORATION_KNOCK_SLACK_YARDS + 0.5f;
        Check("a character past the reach is not knocked", ExplorationKnockDue(f), false);
        f.yardsFromTrigger = 90.f + EXPLORATION_KNOCK_SLACK_YARDS;
        Check("the slack is inclusive", ExplorationKnockDue(f), true);
    }
    {
        ExplorationKnockFacts f = AtNightlash();
        f.reachYards = 0.f;
        f.yardsFromTrigger = 0.f;
        Check("a trigger with no size is never knocked", ExplorationKnockDue(f), false);
    }

    // THE ADAPTER, READ AS TEXT.
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
    {
        std::printf("FAIL cannot read src/mod_overseer.cpp\n");
        return EXIT_FAILURE;
    }
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    Check("the terrain poll runs the drive",
          Has(text, "DriveHeldOutOfWater();\n            DriveQuestExploration();"), true);
    std::size_t const start = text.find("void DriveQuestExploration()");
    std::size_t const end = text.find("static void KeepHeldCharactersStill()", start);
    Check("the drive is defined", start != std::string::npos && end != std::string::npos, true);
    std::string const body = start != std::string::npos && end != std::string::npos
                                 ? text.substr(start, end - start)
                                 : std::string();
    Check("the triggers come from the quest relation table",
          Has(body, "SELECT id, quest FROM areatrigger_involvedrelation"), true);
    Check("the drive asks the shared decision",
          Has(body, "OverseerDecisions::ExplorationKnockDue(facts)"), true);
    Check("a teleport trigger is read so it can be refused",
          Has(body, "sObjectMgr->GetAreaTriggerTeleport(id) != nullptr"), true);
    Check("the knock goes through the core's own handler",
          Has(body, "bot->GetSession()->HandleAreaTriggerOpcode(packet);"), true);
    Check("the drive never credits the quest itself",
          Has(body, "AreaExploredOrEventHappens("), false);
    Check("the roster is still knocked",
          Has(body, "SELECT name FROM overseer_roster WHERE enabled = 1"), true);
    Check("every other online character is looked at",
          Has(body, "ObjectAccessor::GetPlayers()"), true);
    Check("only a bot is knocked, never a person",
          Has(body, "GET_PLAYERBOT_AI(entry.second)") && Has(body, "facts.headless = GET_PLAYERBOT_AI(bot)"),
          true);
    Check("the drive never moves a character itself", Has(body, "MovePoint("), false);
    Check("the drive never uses the roster travel column", Has(body, "travel_npc"), false);

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("quest exploration: all checks passed\n");
    return EXIT_SUCCESS;
}
