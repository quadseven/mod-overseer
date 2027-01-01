/*
 * A family whose raid gathers takes no flight and no far aim of its own
 * (wow-overseer#4874).
 *
 * The head of a raid that could not form rolled a flight upstream and landed
 * thousands of yards from the door, and its followers did the same: the group the
 * dungeon finder had made is the core's, so nothing took `new rpg` off them. The
 * first half checks the rules; the second half reads the adapter, which this job
 * does not compile.
 */

#include "../src/overseer_decisions.h"

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

using namespace OverseerDecisions;

namespace
{

int failures = 0;

void Check(bool ok, char const* what)
{
    if (ok)
        return;
    std::cerr << "FAIL " << what << "\n";
    ++failures;
}

// The text of one member function, up to its closing brace at class depth.
std::string Body(std::string const& text, std::string const& head)
{
    std::size_t const from = text.find(head);
    if (from == std::string::npos)
        return "";
    std::size_t const to = text.find("\n    }\n", from);
    return to == std::string::npos ? "" : text.substr(from, to - from);
}

bool Has(std::string const& text, std::string const& needle)
{
    return text.find(needle) != std::string::npos;
}

std::size_t Count(std::string const& text, std::string const& needle)
{
    std::size_t n = 0;
    for (std::size_t at = text.find(needle); at != std::string::npos;
         at = text.find(needle, at + 1))
        ++n;
    return n;
}

void WhileItWaits()
{
    using Tick = CrossingRpgAction;
    Check(!RaidWaitAllowsRpgAction(true, false, Tick::IdleRoll, false),
          "a waiting member rolls no aim of its own");
    Check(!RaidWaitAllowsRpgAction(true, false, Tick::IdleRoll, true),
          "an old clearance for a flight is no leave to roll");
    Check(!RaidWaitAllowsRpgAction(true, false, Tick::GroundTaxi, false),
          "a waiting member boards no flight this module did not issue");
    Check(!RaidWaitAllowsRpgAction(true, true, Tick::GroundTaxi, false),
          "an errand is no leave for a flight it did not issue");
    Check(RaidWaitAllowsRpgAction(true, false, Tick::GroundTaxi, true),
          "a waiting member boards a flight this module issued");
    Check(RaidWaitAllowsRpgAction(true, true, Tick::IdleRoll, false),
          "a walk under an aim, to the door or the stone, goes on as before");
    Check(RaidWaitAllowsRpgAction(true, false, Tick::Other, false),
          "a waiting member does everything else it did");
    for (Tick const tick : {Tick::Other, Tick::IdleRoll, Tick::GroundTaxi})
        Check(RaidWaitAllowsRpgAction(false, false, tick, false),
              "a member that does not wait is left alone");
}

void WhatIsCalledOff()
{
    Check(RaidWaitCallsOff(false, true), "a far aim begun before the wait ends");
    Check(!RaidWaitCallsOff(true, true), "a far walk under an aim of this module goes on");
    Check(!RaidWaitCallsOff(false, false), "a near status is left alone");
}

void WhenARaidGathers()
{
    for (RaidRunPhase const phase :
         {RaidRunPhase::Form, RaidRunPhase::Assemble, RaidRunPhase::Restage, RaidRunPhase::Enter})
        Check(RaidGathers(phase), RaidRunPhaseName(phase));
    for (RaidRunPhase const phase : {RaidRunPhase::Idle, RaidRunPhase::Hold, RaidRunPhase::Clear,
                                     RaidRunPhase::Recover})
        Check(!RaidGathers(phase), RaidRunPhaseName(phase));
}

void TheWaitEnds()
{
    std::int64_t const start = 1000;
    std::int64_t const minute = 60;
    RaidRunPhase const form = RaidRunPhase::Form;
    RaidWaitClock clock = RaidWaitNext({}, "ubrs", form, false, start);
    Check(!RaidWaitIsOver(clock, start), "the wait begins with the first hold");

    // FORM, ASSEMBLE, RESTAGE and back, and one poll between two attempts.
    for (std::int64_t at = 1; at < 90; ++at)
        clock = RaidWaitNext(clock, "ubrs", at % 20 ? RaidRunPhase::Assemble : RaidRunPhase::Idle,
                             false, start + at * minute);
    Check(!RaidWaitIsOver(clock, start + 90 * minute - 1), "it stands for 90 minutes");
    Check(RaidWaitIsOver(clock, start + 90 * minute), "and ends then, though the raid gathers");
    clock = RaidWaitNext(clock, "ubrs", form, false, start + 95 * minute);
    Check(RaidWaitIsOver(clock, start + 95 * minute), "an ended wait does not begin again");

    Check(!RaidWaitIsOver(RaidWaitNext(clock, "moltencore", form, false, start + 95 * minute),
                          start + 96 * minute),
          "another order has 90 minutes of its own");
    for (RaidRunPhase const phase : {RaidRunPhase::Hold, RaidRunPhase::Clear})
    {
        RaidWaitClock const inside = RaidWaitNext(clock, "ubrs", phase, false, start + 95 * minute);
        Check(!RaidWaitIsOver(RaidWaitNext(inside, "ubrs", form, false, start + 200 * minute),
                              start + 201 * minute),
              "a raid that stood inside gathers anew");
    }
    Check(RaidWaitNext(clock, "", form, false, start).since == 0, "no order, no clock");
    RaidWaitClock const early = RaidWaitNext({}, "ubrs", RaidRunPhase::Idle, false, start);
    Check(!RaidWaitIsOver(early, start + 200 * minute),
          "an order that does not gather yet uses no time");
    Check(RaidWaitIsOver(RaidWaitNext({}, "muster", RaidRunPhase::Idle, true, start),
                         start + 90 * minute),
          "a muster without a phase uses its time");
}

// A raid that gathered for two hours and then went to its door.
void TheStepThroughTheDoorHasItsOwnTime()
{
    std::int64_t const start = 1000;
    std::int64_t const minute = 60;
    std::int64_t const door = start + 120 * minute;
    RaidWaitClock clock = RaidWaitNext({}, "ubrs", RaidRunPhase::Form, false, start);
    Check(RaidWaitIsOver(clock, door - 1), "the gathering's time is over before the door");
    clock = RaidWaitNext(clock, "ubrs", RaidRunPhase::Enter, false, door);
    Check(!RaidWaitIsOver(clock, door), "the step through the door is held");
    Check(!RaidWaitIsOver(clock, door + 30 * minute - 1), "for 30 minutes");

    // Back to the gathering and to the door again: the 30 minutes go on.
    for (std::int64_t at = 1; at < 30; ++at)
        clock = RaidWaitNext(clock, "ubrs", at % 4 ? RaidRunPhase::Assemble : RaidRunPhase::Enter,
                             false, door + at * minute);
    Check(RaidWaitIsOver(clock, door + 30 * minute), "once for an order, not once a try");

    RaidWaitClock quick = RaidWaitNext({}, "ubrs", RaidRunPhase::Form, false, start);
    quick = RaidWaitNext(quick, "ubrs", RaidRunPhase::Enter, false, start + 10 * minute);
    Check(!RaidWaitIsOver(quick, start + 90 * minute - 1), "an early door takes no time away");
    Check(RaidWaitIsOver(quick, start + 90 * minute), "and adds none");
}

void TheAdapter()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    Check(!text.empty(), "src/mod_overseer.cpp is readable");

    std::string const listener = text.substr(
        text.find("class CrossingFlightListener : public ActionExecutionListener"), 3400);
    Check(Has(listener, "!crossing && !errand && !seat && !waits"),
          "the listener does not return early for a waiting member");
    Check(Has(listener, "RaidWaitAllowsRpgAction(waits, crossing || errand, tick,"),
          "the listener asks the wait's rule, with the errand the gate knows");

    std::string const keep = Body(text, "void KeepRaidFamiliesWaiting()");
    Check(Has(keep, "OverseerDecisions::RaidGathers(phase)"), "the poll asks who gathers");
    // A guild's seat has no roster row. It walks to the door by the raid's own walk,
    // and this rule never holds it.
    Check(Has(keep, "_raidRunPhaseByMember") && !Has(keep, "BySeat") &&
              Has(keep, "SteerableAI(bot)"),
          "only the family is held, never a guild's seat");
    Check(Has(keep, "OverseerDecisions::RaidWaitIsOver(clock, now))\n                continue;"),
          "a wait that is over holds nobody");
    Check(Has(keep, "_raidWaitClocks.swap(clocks)"), "the clocks are kept between two polls");
    Check(Has(keep, "ordered = _musteringMembers"),
          "a family whose Molten Core seats gather waits before its job is a raid");
    Check(Has(keep, "gate->waits = true") && Has(keep, "gate->waits = false"),
          "the wait goes up and comes down");
    Check(Has(keep, "OverseerDecisions::RaidWaitCallsOff("), "a far aim is called off");
    // The fence stands in the engine: a hold that ends may hand `new rpg` back.
    Check(!Has(keep, "ChangeStrategy"), "the strategies are not touched");

    std::string const far = Body(text, "static bool IsFarRpgStatus(NewRpgStatus status)");
    for (char const* status : {"RPG_GO_GRIND", "RPG_GO_CAMP", "RPG_DO_QUEST", "RPG_DO_GATHER",
                               "RPG_OUTDOOR_PVP"})
        Check(Has(far, status), status);
    // The module's own near walks are WANDER_NPC, and its flights are stamped.
    for (char const* status : {"RPG_WANDER_NPC", "RPG_REST", "RPG_TRAVEL_FLIGHT"})
        Check(!Has(far, status), status);

    std::string const reload = Body(text, "void ReloadMusteringFamilies()");
    Check(Has(reload, "m.kind = 'raid_muster_start'"), "the muster is read from the bridge's memo");
    Check(Has(reload, "q.status IN ('queued', 'active')"),
          "a memo whose order is gone holds nobody");
    Check(Count(text, "ReloadMusteringFamilies();") == 2,
          "it is read at the start and each minute");

    std::string const quests = Body(text, "void DriveFamilyQuests(");
    Check(Has(quests, "_raidWaiters.count(leaderName)"),
          "the quest drive sends nobody off during the wait, and does again after it");

    std::size_t const seats = text.find("            KeepRaidSeatsOffUnissuedFlights();");
    std::size_t const waits = text.find("            KeepRaidFamiliesWaiting();");
    Check(seats != std::string::npos && waits != std::string::npos && waits > seats &&
              waits - seats < 300,
          "the wait is kept on the clock of the other flight guards");
}

}  // namespace

int main()
{
    WhileItWaits();
    WhatIsCalledOff();
    WhenARaidGathers();
    TheWaitEnds();
    TheStepThroughTheDoorHasItsOwnTime();
    TheAdapter();
    if (failures)
        return EXIT_FAILURE;
    std::cout << "raid family waits: every check passed\n";
    return EXIT_SUCCESS;
}
