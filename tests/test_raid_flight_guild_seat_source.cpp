/*
 * The wiring of tests/test_raid_flight_guild_seat.cpp in the adapter: the
 * flight reader asks the rule before it stops at an unsteered member, the facts
 * come from the raid run, the roster and the session, and a flight that leaves
 * seats behind says how many. What the rule decides is tested there, not here.
 */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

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

bool Before(std::string const& text, std::string const& first, std::string const& second)
{
    std::size_t const a = text.find(first);
    return a != std::string::npos && text.find(second, a) != std::string::npos;
}

}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    std::string const seat = Body(text, "    void ReadPartyFlightSeat(");
    Check(Before(seat, "RaidLeavesOutOfFlight(leader, member, seat.read.steerable);",
                 "if (!seat.read.steerable)\n            return;"),
          "the seat reader asks the rule before it returns for an unsteered member");

    std::string const phase = Body(text, "    OverseerDecisions::RaidRunPhase RaidPhaseHeadedBy(");
    Check(Has(phase, "if (run.head == name)\n                return run.phase;"),
          "the phase is of the raid run this leader heads");

    std::string const rule = Body(text, "    bool RaidLeavesOutOfFlight(");
    Check(Has(rule, "facts.headPhase = RaidPhaseHeadedBy(leader->GetName());") &&
              Has(rule, "group->isRaidGroup() && member->GetGroup() == group;") &&
              Has(rule, "facts.rosterKnown = g_rosterKnown.load(std::memory_order_relaxed);") &&
              Has(rule, "facts.onRoster = OnRoster(member->GetName());") &&
              Has(rule, "session && OverseerCompat::SessionIsHeadless(*session);") &&
              Has(rule, "return OverseerDecisions::RaidLeavesSeatOutOfFlight(facts);"),
          "the facts are the run, the raid, the roster and the session");

    std::string const consider = Body(text, "    bool ConsiderFlight(");
    Check(Before(consider, "if (plan.verdict != OverseerDecisions::PartyFlightVerdict::Fly)",
                 "if (plan.raidSeatsLeftOut)") &&
              Before(consider, "if (plan.raidSeatsLeftOut)",
                     "botAI->rpgInfo.ChangeToTravelFlight(fmEntry, fmPos, path);"),
          "the number of seats left out is said only where the leader's flight starts");

    if (failures)
        return EXIT_FAILURE;
    std::cout << "raid flight guild seat source: ok\n";
    return EXIT_SUCCESS;
}
