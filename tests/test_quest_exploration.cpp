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
using OverseerDecisions::ExplorationWalkSightingDue;
using OverseerDecisions::ExplorationWalkSightingLine;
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

// The ticket's own case, at a chosen distance: The Forgotten Pools (870),
// trigger 216, a nine-yard sphere (the ticket measures the radius), on the
// bot's own map, walked by a headless bot holding the quest incomplete.
ExplorationKnockFacts AtForgottenPools(float yards)
{
    ExplorationKnockFacts facts;
    facts.headless = true;
    facts.alive = true;
    facts.incomplete = true;
    facts.sameMap = true;
    facts.reachYards = 9.f;
    facts.yardsFromTrigger = yards;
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

    // THE LONE QUESTER'S ARRIVAL GATE (#1856). The planner patch walks a
    // directed quester to its trigger's centre and selects no trigger whose
    // reach is under five yards, so the smallest trigger it can pick still
    // swallows the walk's landing - and the knock contract credits a bot
    // standing there.
    {
        ExplorationKnockFacts f;
        f.headless = true;
        f.alive = true;
        f.incomplete = true;
        f.sameMap = true;
        f.reachYards = TriggerReachYards(5.f, 0, 0, 0);
        f.yardsFromTrigger = 0.f;
        Check("a bot standing on the smallest selectable trigger is knocked",
              ExplorationKnockDue(f), true);
    }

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

    // THE WALK'S SIGHTING (#1856). The knock speaks only at the moment of
    // credit, so the character still on the way is the log's blind spot: a
    // directed quester's walk to The Forgotten Pools is twenty minutes and
    // more of silence. The same facts answer a second question - the knock's
    // gates all holding, with only the distance missing - and the sighting is
    // that character, named once.
    Check("a lone quester far from its trigger is a sighting",
          ExplorationWalkSightingDue(AtForgottenPools(5231.f)), true);
    Check("the slack's far edge is still the knock's moment, not a sighting",
          ExplorationWalkSightingDue(AtForgottenPools(9.f + EXPLORATION_KNOCK_SLACK_YARDS)),
          false);
    Check("past the slack the sighting is due",
          ExplorationWalkSightingDue(AtForgottenPools(9.f + EXPLORATION_KNOCK_SLACK_YARDS + 0.5f)),
          true);
    Check("a sighting is never a person",
          ExplorationWalkSightingDue([] { auto f = AtForgottenPools(5231.f); f.headless = false;
                                         return f; }()),
          false);
    Check("an explored quest is not sighted",
          ExplorationWalkSightingDue([] { auto f = AtForgottenPools(5231.f); f.explored = true;
                                         return f; }()),
          false);
    Check("a dead character is not sighted",
          ExplorationWalkSightingDue([] { auto f = AtForgottenPools(5231.f); f.alive = false;
                                         return f; }()),
          false);
    Check("a quest not incomplete is not sighted",
          ExplorationWalkSightingDue([] { auto f = AtForgottenPools(5231.f); f.incomplete = false;
                                         return f; }()),
          false);
    Check("a character on another map is not sighted",
          ExplorationWalkSightingDue([] { auto f = AtForgottenPools(5231.f); f.sameMap = false;
                                         return f; }()),
          false);
    Check("a teleport trigger is never sighted",
          ExplorationWalkSightingDue([] { auto f = AtForgottenPools(5231.f); f.teleport = true;
                                         return f; }()),
          false);
    Check("a trigger with no size is never sighted: no walk pays off there",
          ExplorationWalkSightingDue([] { auto f = AtForgottenPools(5231.f); f.reachYards = 0.f;
                                         return f; }()),
          false);

    // THE LINE. Hand-worked against the ticket's numbers (quest 870, trigger
    // 216) and the measured Nightlash distance; the sentence names the
    // character, the quest, the trigger and the yards, and claims no walk.
    {
        std::string const line = ExplorationWalkSightingLine("Catil", 870, 216, 48.0f);
        Check("the sighting names the character", Has(line, "'Catil'"), true);
        Check("the sighting names the quest", Has(line, "quest 870"), true);
        Check("the sighting names the trigger", Has(line, "exploration trigger 216"), true);
        Check("the sighting names the yards", Has(line, "48.0 yards"), true);
        Check("the sighting says which end of the reach it is on",
              Has(line, "outside knock reach"), true);
        Check("the sighting claims no walk happening",
              Has(line, "is walking") || Has(line, "is being walked"), false);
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

    // THE WALK'S SIGHTING, WIRED (#1856). The refusal the drive does not keep
    // silent is the out-of-reach one: the shared decision says when it is a
    // sighting, the shared turn says it once per state and retires it, and
    // the adapter only feeds facts and keeps the book.
    Check("the drive asks the shared sighting decision",
          Has(body, "OverseerDecisions::ExplorationWalkSightingDue(facts)"), true);
    Check("the drive asks the shared turn, not an inline book",
          Has(body, "OverseerDecisions::ExplorationWalkSightingSays(") &&
              Has(body, "_explorationWalkSaid = turn.bookAfter;"),
          true);
    Check("the sighting keeps a once-per-state book",
          Has(text, "std::map<std::string, std::string> _explorationWalkSaid;"), true);
    Check("a credit is handed to the turn, not erased inline",
          Has(body, "walkCredited.insert(bot->GetName()"), true);

    // THE TURN, DRIVEN (#1856). The once-per-state promise is behavior, not a
    // string: two polls of the same state say one line; a state the poll no
    // longer sees is retired and says again only when it is held afresh; a
    // credit this poll says nothing and closes the story.
    {
        std::map<std::string, OverseerDecisions::ExplorationWalkSighting> seen;
        OverseerDecisions::ExplorationWalkSighting s;
        s.name = "Catil";
        s.questId = 870;
        s.triggerId = 216;
        s.yardsFromTrigger = 48.f;
        seen.emplace("Catil/870", s);

        auto const first = OverseerDecisions::ExplorationWalkSightingSays(
            seen, {}, std::set<std::string>());
        Check("a first sighting says one line", first.lines.size() == 1, true);
        Check("the book takes the said trigger",
              first.bookAfter.count("Catil/870") &&
                  first.bookAfter.at("Catil/870") == "216",
              true);

        auto const second = OverseerDecisions::ExplorationWalkSightingSays(
            seen, first.bookAfter, std::set<std::string>());
        Check("the same state next poll says nothing", second.lines.empty(), true);
        Check("the unchanged book is kept",
              second.bookAfter.count("Catil/870") &&
                  second.bookAfter.at("Catil/870") == "216",
              true);

        auto const gone = OverseerDecisions::ExplorationWalkSightingSays(
            {}, first.bookAfter, std::set<std::string>());
        Check("a state the poll no longer sees is retired", gone.bookAfter.empty(), true);
        Check("a retired state says nothing on the way out", gone.lines.empty(), true);

        auto const afresh = OverseerDecisions::ExplorationWalkSightingSays(
            seen, gone.bookAfter, std::set<std::string>());
        Check("a state held afresh is named again", afresh.lines.size() == 1, true);

        auto const credited = OverseerDecisions::ExplorationWalkSightingSays(
            seen, first.bookAfter, std::set<std::string>{"Catil/870"});
        Check("a credit this poll says nothing", credited.lines.empty(), true);
        Check("a credit closes the story in the book too", credited.bookAfter.empty(), true);

        // A quest with two triggers: the nearest one the walk could land in
        // is the one the line names, and the farther one says nothing.
        std::map<std::string, OverseerDecisions::ExplorationWalkSighting> two;
        two.emplace("Catil/870", s);
        OverseerDecisions::ExplorationWalkSighting nearer = s;
        nearer.triggerId = 217;
        nearer.yardsFromTrigger = 30.f;
        auto const moved = OverseerDecisions::ExplorationWalkSightingSays(
            {{"Catil/870", nearer}}, first.bookAfter, std::set<std::string>());
        Check("a changed nearest trigger is named once", moved.lines.size() == 1, true);
        Check("the line names the nearer trigger",
              !moved.lines.empty() && Has(moved.lines.front(), "trigger 217"), true);
        Check("the book takes the new trigger",
              moved.bookAfter.count("Catil/870") &&
                  moved.bookAfter.at("Catil/870") == "217",
              true);
    }

    // THE PLANNER PATCH, READ AS TEXT (#1856). The walk a lone quester takes
    // is the patch's to prove: it sets the planner's ordinary walk target and
    // nothing else - no packet, no credit, no teleport, no wheel.
    std::ifstream patchFile("patches/mod-playerbots/0033-a-lone-quest-walks-to-its-exploration-trigger.patch");
    if (!patchFile)
    {
        std::printf("FAIL cannot read the exploration walk patch\n");
        return EXIT_FAILURE;
    }
    std::string const patchText((std::istreambuf_iterator<char>(patchFile)),
                                std::istreambuf_iterator<char>());
    // The WHY header narrates; only the diff body can do something.
    std::size_t const diffStart = patchText.find("diff --git");
    std::string const patch =
        diffStart == std::string::npos ? std::string() : patchText.substr(diffStart);
    Check("the patch has a diff body", !patch.empty(), true);
    Check("the patch resolves the walk target through the planner's own field",
          Has(patch, "SelectExplorationTriggerPos(questId, data.pos)"), true);
    Check("the patch reads the quest relation once",
          Has(patch, "SELECT id, quest FROM areatrigger_involvedrelation"), true);
    Check("the patch keeps its floor above the walk's landing",
          Has(patch, "ExplorationTriggerMinReach = 5.0f"), true);
    Check("the patch refuses a teleport trigger",
          Has(patch, "GetAreaTriggerTeleport(id)"), true);
    Check("the patch never sends the area-trigger packet",
          Has(patch, "CMSG_AREATRIGGER") || Has(patch, "HandleAreaTriggerOpcode"), false);
    Check("the patch never credits the quest itself",
          Has(patch, "AreaExploredOrEventHappens("), false);
    Check("the patch never teleports a character", Has(patch, "TeleportTo("), false);
    Check("the patch never moves a character itself", Has(patch, "MovePoint("), false);
    Check("the patch never writes the roster travel column", Has(patch, "travel_npc"), false);

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("quest exploration: all checks passed\n");
    return EXIT_SUCCESS;
}
