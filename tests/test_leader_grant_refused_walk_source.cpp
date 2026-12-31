/*
 * Source contract: the leadership `new rpg` grant waits for a refused walk
 * (mod-overseer ticket 1932). The rule itself is driven in
 * tests/test_refusal_holds_wheel.cpp; this file pins only the wiring:
 *
 *  - the grant's own condition asks the travel book;
 *  - the travel book reads with FindState, which creates no record, and passes
 *    the limit DriveTravel gives the errand up at.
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
    std::cerr << "FAIL " << what << "\n";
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

    // The grant's condition, from its first operand to the brace that opens
    // the block it guards.
    std::size_t const condition = text.find(
        "if (mayCarry && !leaderAI->HasStrategy(\"new rpg\", BOT_STATE_NON_COMBAT) &&");
    if (condition == std::string::npos)
        return Fail("cannot find the leader grant's condition");
    std::size_t const block = text.find("\n            {\n", condition);
    if (block == std::string::npos)
        return Fail("cannot find the leader grant's block");
    std::string const asked = text.substr(condition, block - condition);
    if (asked.find("!_travelAims.FootingRefusalHoldsTheWheel(leaderName))") == std::string::npos)
        return Fail("the leader grant must wait for a refused walk");
    if (text.substr(block, 200).find("leads but did not carry") == std::string::npos)
        return Fail("the condition found is not the leader grant's");

    // The whole method, to its closing brace, so nothing else can be in it.
    if (text.find("    bool FootingRefusalHoldsTheWheel(std::string const& name) const\n"
                  "    {\n"
                  "        TravelState const* const state = FindState(name);\n"
                  "        return state &&\n"
                  "               OverseerDecisions::FootingRefusalHoldsTheWheel(state->footing,\n"
                  "                                                              "
                  "TRAVEL_GROUND_REFUSAL_LIMIT);\n"
                  "    }\n") == std::string::npos)
        return Fail("the travel book must read without a record and pass the give-up limit");

    // The same limit reaches the call that decides the give-up.
    std::size_t const refused = text.find("OverseerDecisions::FootingRefused(\n");
    if (refused == std::string::npos ||
        text.substr(refused, text.find(';', refused) - refused)
                .find("TRAVEL_GROUND_REFUSAL_LIMIT") == std::string::npos)
        return Fail("DriveTravel must give up at the same limit");

    std::cout << "ok\n";
    return EXIT_SUCCESS;
}
