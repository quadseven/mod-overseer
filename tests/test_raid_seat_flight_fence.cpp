/*
 * An idle raid seat stays off flights nobody ordered (#2053).
 *
 * Upstream rolls a random status from idle, a flight to a random zone among
 * them, and a guild seat with no errand had no fence against it. The first half
 * checks the two rules; the second half reads the adapter, which this job does
 * not compile.
 */

#include "../src/overseer_decisions.h"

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

void TheRule()
{
    using Tick = CrossingRpgAction;
    Check(!RaidSeatAllowsRpgAction(true, Tick::GroundTaxi, false),
          "a fenced seat does not board a flight this module did not issue");
    Check(RaidSeatAllowsRpgAction(true, Tick::GroundTaxi, true),
          "a fenced seat boards a flight this module issued");
    Check(RaidSeatAllowsRpgAction(true, Tick::IdleRoll, false),
          "a fenced seat still rolls its idle status");
    Check(RaidSeatAllowsRpgAction(true, Tick::Other, false),
          "a fenced seat does everything else it did");
    Check(RaidSeatAllowsRpgAction(false, Tick::GroundTaxi, false),
          "a character without the fence flies as before");
}

void WhoIsFenced()
{
    Check(RaidSeatIsFenced(true, false, 60), "a level 60 guild seat is fenced");
    Check(!RaidSeatIsFenced(true, true, 60), "a family member is not, its own guards cover it");
    Check(!RaidSeatIsFenced(true, false, 59), "a seat still levelling is not");
    Check(!RaidSeatIsFenced(false, false, 60), "a character off the lineup is not");
}

void TheAdapter()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    Check(!text.empty(), "src/mod_overseer.cpp is readable");

    std::string const listener = text.substr(
        text.find("class CrossingFlightListener : public ActionExecutionListener"), 3000);
    Check(Has(listener, "OverseerDecisions::RaidSeatAllowsRpgAction(seat, tick,"),
          "the flight listener asks the seat's rule");
    Check(Has(listener, "!crossing && !errand && !seat"),
          "the listener does not return early for a fenced seat");
    Check(Has(listener, "_gate->issued == stamp || _gate->errandIssued == stamp"),
          "a leg issued for a crossing or an errand passes the seat's fence");

    // Set idle on the refusal, so the next tick rolls again (the status update
    // has the higher relevance) and the seat never walks to the flight master.
    Check(Has(listener, "if (tick == Tick::GroundTaxi)\n                _ai->rpgInfo.ChangeToIdle();"),
          "a refused flight sends the seat back to a new roll");

    // EVERY FLIGHT OF THIS MODULE IS STAMPED. Wherever the flight status is set,
    // its clearance follows; without one the fence would refuse the module's own
    // leg.
    std::size_t issues = 0;
    for (std::size_t at = text.find("rpgInfo.ChangeToTravelFlight("); at != std::string::npos;
         at = text.find("rpgInfo.ChangeToTravelFlight(", at + 1))
    {
        ++issues;
        Check(Has(text.substr(at, 700), "AuthorizeErrandFlight("), "an issued flight is stamped");
    }
    Check(issues > 0, "the module issues its flights in this file");

    std::string const reload = Body(text, "void ReloadFlightFenceSeats()");
    Check(Has(reload, "_lineupSeats.swap(names)"),
          "each read replaces the lineup, so a seat taken off it is free without a restart");

    std::string const keep = Body(text, "void KeepRaidSeatsOffUnissuedFlights()");
    Check(Has(keep, "OverseerDecisions::RaidSeatIsFenced("), "the poll asks who is fenced");
    Check(Has(keep, "OnRoster(name)"), "the poll reads the roster");
    Check(Has(keep, "= GET_PLAYERBOT_AI(bot);") && !Has(keep, "= SteerableAI(bot)"),
          "a guild seat is on no roster, so the steering test would skip every one");
    Check(Has(keep, "OverseerCompat::SessionIsHeadless(*bot->GetSession())"),
          "a character a person plays is left alone");
    Check(Has(keep, "gate->seat = false"), "a seat off the lineup has its fence taken down");
    Check(Has(keep, "GetStatus() == RPG_TRAVEL_FLIGHT"),
          "a new gate waits while a flight is under way, whose stamp it never saw");

    std::size_t const roamers = text.find("            KeepRoamersGrounded();");
    std::size_t const seats = text.find("            KeepRaidSeatsOffUnissuedFlights();");
    Check(roamers != std::string::npos && seats != std::string::npos && seats > roamers &&
              seats - roamers < 400,
          "the fence is kept on the same clock as the other flight guards");
}

}  // namespace

int main()
{
    TheRule();
    WhoIsFenced();
    TheAdapter();
    if (failures)
        return EXIT_FAILURE;
    std::cout << "raid seat flight fence: every check passed\n";
    return EXIT_SUCCESS;
}
