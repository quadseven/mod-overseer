/*
 * Source contract for the map a member comes out on.
 *
 * The rule is proved in test_exit_landing_map.cpp. What only the adapter can get
 * wrong is whether it asks: an unread landing means the door's map, so a fact
 * builder that never reads it keeps the refusal of 2026-12-23. Two builders
 * exist, the exit hearth and the evacuation, and both must ask.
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

// The text from `from` to the next `until` after it, or empty.
std::string Between(std::string const& text, std::string const& from, std::string const& until)
{
    std::size_t const start = text.find(from);
    if (start == std::string::npos)
        return "";
    std::size_t const end = text.find(until, start);
    if (end == std::string::npos)
        return "";
    return text.substr(start, end - start);
}

bool Has(std::string const& text, char const* what)
{
    return text.find(what) != std::string::npos;
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    std::string const reader = Between(text, "static void ReadExitLanding(", "\n    }\n");
    if (!Has(reader, "landing.inFinderGroup = group && group->isLFGGroup();") ||
        !Has(reader, "bot->GetMap()->IsDungeon();") ||
        !Has(reader, "bot->GetEntryPoint().GetMapId();") ||
        !Has(reader, "landing.entryPointKnown = entryMap != MAPID_INVALID;") ||
        !Has(reader, "OverseerDecisions::ExitLandingMapFor(landing);"))
        return Fail("the landing must be read from the member's group, map and entry point");

    std::string const exitHearths =
        Between(text, "bool DriveExitHearths(", "OverseerDecisions::ExitStep(reading)");
    if (!Has(exitHearths, "ReadExitLanding(bot, member.facts);"))
        return Fail("DriveExitHearths must read where each member comes out");

    std::string const evacuation =
        Between(text, "if (groundGaveUp)\n", "OverseerDecisions::DecideEvacuationWay(");
    if (!Has(evacuation, "ReadExitLanding(bot, facts);"))
        return Fail("the evacuation must read where each member comes out");

    std::cout << "exit landing map source contract: ok\n";
    return EXIT_SUCCESS;
}
