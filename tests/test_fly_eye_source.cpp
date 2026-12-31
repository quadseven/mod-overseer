/*
 * Source contract for `fly-eye` (wow-overseer#3666).
 *
 * The flight is proved in test_fly_eye.cpp. What only the adapter can get wrong
 * is pinned here as text: the row is routed ahead of the quest uses, the poll
 * moves the flight on, the hold sweep knows about it, the Eye is flown and never
 * teleported, its spells go through the client's own packet, and no credit is
 * given by hand.
 */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int failures = 0;

// The text of the member function that starts at `signature`, up to the next
// line that closes a member function at the class's indentation.
std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

void Expect(bool condition, std::string const& what)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << what << "\n";
        ++failures;
    }
}

bool Has(std::string const& hay, char const* needle)
{
    return hay.find(needle) != std::string::npos;
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    Expect(!text.empty(), "src/mod_overseer.cpp is readable");

    std::size_t const flight =
        text.find("kind == \"quest\" && OverseerDecisions::IsFlyEyeRow(command)");
    std::size_t const use =
        text.find("kind == \"quest\" && OverseerDecisions::IsQuestUseRow(command)");
    Expect(flight != std::string::npos && use != std::string::npos && flight < use,
           "a fly-eye row is routed on kind='quest' ahead of the quest uses");
    Expect(Has(text, "detail = DoFlyEye(player, command, status, rowResult, id);"),
           "the route reaches DoFlyEye");
    Expect(Has(Body(text, "void DeliverPendingCommands("), "ResolveEyeFlights(sincePollMs);"),
           "every poll moves the flights on");
    Expect(Has(Body(text, "bool ARowStillOwnsTheHold("), "flight : _eyeFlights"),
           "the hold sweep leaves a flying character held");

    // The way to the mechanism is the gryphon: its rider is held where it lands.
    std::size_t const click = text.find("status = ClickGryphonAtArrival(bot, ev, check.id, reason);");
    Expect(click != std::string::npos &&
               text.substr(click, 500).find("_gryphonRiders[check.targetName] = 0;") !=
                   std::string::npos,
           "a gryphon click that lifted the knight is remembered");
    Expect(Has(Body(text, "void DeliverPendingCommands("), "SettleGryphonRiders(sincePollMs);") &&
               Has(Body(text, "void SettleGryphonRiders("), "SettleOnTheDeck(who, "),
           "every poll settles the riders that landed");

    std::string const start = Body(text, "char const* DoFlyEye(");
    for (char const* needed : {"QuestUserFacts(who, FLY_EYE_HOLD_VERB)", "D::QuestUseGate(gate)",
                               "HoldStillAndReport(", "DriveGameObjectUse(",
                               "_eyeFlights.push_back("})
        Expect(Has(start, needed), std::string("DoFlyEye uses ") + needed);

    std::string const poll = Body(text, "void ResolveEyeFlights(");
    for (char const* needed : {"D::NextEyeStep(facts, flight.ending)", "who->GetCharm()",
                               "eye->GetMotionMaster()->MovePoint(",
                               "DriveEyeCast(who, eye, flight.errand->siphonSpell)",
                               "DriveEyeCast(who, eye, flight.errand->recallSpell)",
                               "ReleaseHold(", "WriteCommandRow("})
        Expect(Has(poll, needed), std::string("ResolveEyeFlights uses ") + needed);

    std::string const cast = Body(text, "static void DriveEyeCast(");
    Expect(Has(cast, "HandlePetCastSpellOpcode(raw)"),
           "the Eye casts through the client's own packet");

    for (std::string const& body : {start, poll, cast})
        for (char const* never : {"NearTeleportTo", "TeleportTo(", "->CastSpell(", "KilledMonster",
                                  "CompleteQuest", "AreaExploredOrEventHappens"})
            Expect(!Has(body, never), std::string("the flight never uses ") + never);

    if (failures)
        return EXIT_FAILURE;
    std::cout << "fly-eye wiring: ok\n";
    return EXIT_SUCCESS;
}
