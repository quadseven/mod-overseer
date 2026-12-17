/*
 * Source contract: the leadership `new rpg` re-grant waits for a refused walk
 * to let go of the wheel (mod-overseer ticket 1932).
 *
 * KeepRosterFollowing's leader block grants `new rpg` whenever a walking
 * intent holds the leader and the strategy is missing. The travel drive's
 * refusal branch makes that condition true on every refused poll - it stops
 * the walk, takes `new rpg` off and idles the status precisely so nothing
 * moves the character from ground no bearing could prove. A re-grant there
 * hands upstream's own status update the wheel at that spot, and upstream
 * turns an idle status into a randomly chosen destination on its next tick.
 *
 * What this file pins, because only the adapter can get it wrong:
 *
 *  - the leader grant is conditioned on the travel book's refused-walk
 *    query, and the query sits in the guard before the grant it gates;
 *  - the travel book's query is const and non-creating (FindState, not
 *    StateFor) and routes through the decisions function;
 *  - the decisions function exists in the decisions header and translation
 *    unit, where the behavior test drives it.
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

std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    std::string const roster = Body(text, "    void KeepRosterFollowing(");
    if (roster.empty())
        return Fail("cannot find KeepRosterFollowing");

    std::size_t const guard =
        roster.find("!_travelAims.FootingRefusalHoldsTheWheel(leaderName)");
    if (guard == std::string::npos)
        return Fail("the leader grant must be conditioned on the refused-walk "
                    "query");
    // Anchored after the guard: the function body quotes the grant warning in
    // a comment block long before the grant itself, and an unanchored find
    // lands on the quote.
    std::size_t const warn = roster.find("leads but did not carry", guard);
    if (warn == std::string::npos)
        return Fail("cannot find the leader grant warning");
    std::size_t const grant =
        roster.find("ChangeStrategy(\"+new rpg\"", warn);
    if (grant == std::string::npos)
        return Fail("cannot find the leader grant");
    if (guard > warn || warn > grant)
        return Fail("the refused-walk query must sit in the guard, before the "
                    "grant it gates");

    std::string const book =
        Body(text, "    bool FootingRefusalHoldsTheWheel(std::string const& name) const");
    if (book.empty())
        return Fail("the travel book must expose a const refused-walk query");
    if (book.find("FindState(") == std::string::npos)
        return Fail("the refused-walk query must read without creating a "
                    "record (FindState)");
    if (book.find("OverseerDecisions::FootingRefusalHoldsTheWheel(") == std::string::npos)
        return Fail("the refused-walk query must route through the decisions "
                    "function");

    std::ifstream decisions("src/overseer_decisions.h");
    if (!decisions)
        return Fail("cannot read src/overseer_decisions.h");
    std::string const header((std::istreambuf_iterator<char>(decisions)),
                             std::istreambuf_iterator<char>());
    if (header.find("bool FootingRefusalHoldsTheWheel(FootingRefusalState const& "
                    "footing);") == std::string::npos)
        return Fail("the decisions header must declare the refused-walk query");

    std::ifstream decisionsCpp("src/overseer_decisions.cpp");
    if (!decisionsCpp)
        return Fail("cannot read src/overseer_decisions.cpp");
    std::string const impl((std::istreambuf_iterator<char>(decisionsCpp)),
                           std::istreambuf_iterator<char>());
    if (impl.find("bool FootingRefusalHoldsTheWheel(FootingRefusalState const& footing)") ==
        std::string::npos)
        return Fail("the decisions unit must implement the refused-walk query");

    std::cout << "ok\n";
    return EXIT_SUCCESS;
}
