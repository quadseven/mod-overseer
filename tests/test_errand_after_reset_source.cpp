/* Source contract for an errand whose character had its strategies rebuilt under it
 * (mod-overseer#1534).
 *
 * When a party's leader logs out, upstream rebuilds every follower's strategies from
 * the class defaults: `new rpg` goes, `follow` and the diverters come back, and the
 * travel status keeps the flight order. The drive then read "on its way to the flight
 * master" and waited, while `follow` walked the character straight for its leader.
 *
 * The rules are tested in test_aimed_mover.cpp and test_travel_focus_diverter.cpp;
 * this pins where the adapter asks them.
 */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int Fail(char const* what)
{
    std::cerr << what << "\n";
    return EXIT_FAILURE;
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    std::size_t const hold = text.find("if (state.flightSince && ownLeg)\n                {");
    if (hold == std::string::npos)
        return Fail("cannot find where the flight leg is held open");
    std::size_t const waits =
        text.find("TRAVEL_FLIGHT_BACKSTOP_SECONDS)\n                        continue;", hold);
    if (waits == std::string::npos)
        return Fail("cannot find where the held leg ends the poll");
    std::string const held = text.substr(hold, waits - hold);
    std::size_t const asked = held.find("OverseerDecisions::AimedMoverGrants(mover)");
    std::size_t const given = held.find("LendTheWheel(name, botAI)");
    if (asked == std::string::npos || given == std::string::npos || given < asked)
        return Fail("a held flight leg must give a lost `new rpg` back by the shared rule");
    std::size_t const lend = text.find("    bool LendTheWheel(");
    std::string const lent = lend == std::string::npos ? "" : text.substr(lend, 500);
    std::size_t const grant = lent.find("ChangeStrategy(\"+new rpg\", BOT_STATE_NON_COMBAT)");
    std::size_t const readBack = lent.find("if (!CanBeSentToNpc(botAI))");
    if (grant == std::string::npos || readBack == std::string::npos || readBack < grant)
        return Fail("the shared grant must put `new rpg` on and read it back");
    if (held.find("LOG_WARN(") == std::string::npos)
        return Fail("giving the wheel back on a flight leg must be said");

    // The hold on purpose and the refusals end the poll above, on the same reading.
    std::size_t const mover = text.rfind("OverseerDecisions::AimedMover const mover =", hold);
    std::size_t const onPurpose =
        text.find("if (mover == OverseerDecisions::AimedMover::HeldOnPurpose)", mover);
    if (mover == std::string::npos || onPurpose == std::string::npos || onPurpose > hold)
        return Fail("a character held on purpose must be passed over before the flight leg");

    std::size_t const take = text.find("std::string TakeDownDiverters(");
    std::size_t const takeEnd = text.find("std::string AssertTravelFocus(", take);
    if (take == std::string::npos || takeEnd == std::string::npos)
        return Fail("cannot find TakeDownDiverters");
    std::string const body = text.substr(take, takeEnd - take);
    std::size_t const step = body.find("OverseerDecisions::TravelDiverterStep(");
    std::size_t const present = body.find("StrategyPresent(botAI, StrategyItem{strategy, false})");
    if (step == std::string::npos || present == std::string::npos || present < step)
        return Fail("the engine must be asked about a diverter already on record too");
    if (body.find("DiverterStep::TakeAndRecord") == std::string::npos)
        return Fail("only a diverter not yet on record may join the restore list");

    std::cout << "errand after a strategy reset source: ok\n";
    return EXIT_SUCCESS;
}
