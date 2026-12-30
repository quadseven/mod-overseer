// A flight that stands still in the air is carried on along its own taxi path
// (#2021): over a map border, where only a client's answer moves it.

#include "overseer_decisions.h"

#include <fstream>
#include <iostream>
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
    std::cerr << "FAIL " << what << "\n";
    ++failures;
}

StandingFlightFacts AtTheBorder()
{
    StandingFlightFacts facts;
    facts.inFlight = true;
    facts.splineEnded = true;
    facts.flightDrives = true;
    facts.node = 41;
    facts.nodes = 80;
    facts.lastNodeOnThisMap = true;
    return facts;
}

StandingFlightStep Step(StandingFlightFacts const& facts,
                        std::int64_t seconds = STANDING_FLIGHT_SECONDS, unsigned tries = 0)
{
    return StandingFlight(facts, seconds, tries);
}

}  // namespace

int main()
{
    auto const border = AtTheBorder();
    Check("at the border it goes over to the other map", Step(border) == StandingFlightStep::Cross);

    auto inside = border;
    inside.lastNodeOnThisMap = false;
    Check("one whose next point is on its own map is left alone",
          Step(inside) == StandingFlightStep::Leave);
    Check("and is not named in the log either, however long it stands",
          Step(inside, STANDING_FLIGHT_SECONDS, STANDING_FLIGHT_TRIES) ==
              StandingFlightStep::Leave);

    Check("the bot module answers first, for as long as the wait lasts",
          Step(border, STANDING_FLIGHT_SECONDS - 1) == StandingFlightStep::Wait);

    auto moving = border;
    moving.splineEnded = false;
    Check("a flight that moves is left alone", Step(moving) == StandingFlightStep::Leave);
    auto ported = border;
    ported.teleporting = true;
    Check("one that is being teleported is left alone",
          Step(ported) == StandingFlightStep::Leave);
    auto walking = border;
    walking.inFlight = false;
    Check("one that is not in flight is left alone", Step(walking) == StandingFlightStep::Leave);

    auto noDriver = border;
    noDriver.flightDrives = false;
    Check("without the flight's own movement nothing is made up",
          Step(noDriver) == StandingFlightStep::GiveUp);
    auto last = border;
    last.node = last.nodes - 1;
    Check("at the last node there is nowhere to go on to",
          Step(last) == StandingFlightStep::GiveUp);
    Check("after its tries it is given up",
          Step(border, STANDING_FLIGHT_SECONDS, STANDING_FLIGHT_TRIES) ==
              StandingFlightStep::GiveUp);
    Check("the last try is still made",
          Step(border, STANDING_FLIGHT_SECONDS, STANDING_FLIGHT_TRIES - 1) ==
              StandingFlightStep::Cross);

    std::ifstream input("src/mod_overseer.cpp");
    std::string const source((std::istreambuf_iterator<char>(input)), {});
    auto const from = source.find("    void CarryStandingFlights()");
    Check("the adapter is there", from != std::string::npos);
    if (from != std::string::npos)
    {
        std::string const drive = source.substr(from, source.find("\n    }\n", from) - from);
        auto const written = drive.find("WriteMovementInfo(&done, &movement);");
        auto const counter = drive.find("done << bot->movespline->GetId();");
        auto const told = drive.find("HandleMoveSplineDoneOpcode(done);");
        Check("the core is told what a client tells it, in the order it reads",
              written != std::string::npos && written < counter && counter < told &&
                  told != std::string::npos);
        Check("nothing here moves the character itself",
              drive.find("TeleportTo(") == std::string::npos);
        Check("the core's own test for a crossing stands in front",
              drive.find("next && next->map_id != bot->GetMapId()") != std::string::npos &&
                  drive.find("(!facts.lastNodeOnThisMap || coreCrosses)") != std::string::npos);
        Check("a character with a client is not touched",
              drive.find("SteerableAI(entry.second)") != std::string::npos);
        Check("the roster poll calls it",
              source.find("            CarryStandingFlights();") != std::string::npos);
    }

    if (failures)
        return 1;
    std::cout << "standing flight: all checks passed\n";
    return 0;
}
