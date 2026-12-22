/*
 * Source contract: the family clearing watchdog reads the dungeon module's stop
 * text from the whole party, never from the run's leader alone (#1483).
 *
 * The dungeon module logs its stop on its own elected leader's context, which
 * need not be the run's leader. #1678 moved the party-wait re-arm onto
 * PartyBrainStopReason, but three other reads in RunClearingWatchdog still
 * asked DungeonBrainStopReason(leader):
 *
 *  - the movement measure, so a stopped module's party still counted yards as
 *    progress whenever the stop sat on another member;
 *  - the "All bosses cleared!" proof, so a module that counted every boss down
 *    on another member left the run booked stalled instead of complete (the
 *    #1322 defect again, for any run whose leader is not the module's leader);
 *  - the stalled row's words, which then named no module stop at all.
 *
 * What each decision answers is proved in test_dungeon_stall.cpp and
 * test_dungeon_complete.cpp. This file pins only what the adapter can get
 * wrong: that no read in the watchdog goes to the leader alone.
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

    std::string const watchdog = Body(text, "    bool RunClearingWatchdog(");
    if (watchdog.empty())
        return Fail("cannot find RunClearingWatchdog");

    if (watchdog.find("DungeonBrainStopReason(") != std::string::npos)
        return Fail("the watchdog reads a stop text from the leader alone (#1483)");

    // The movement measure is DungeonClearWatchdogYards inside FamilyClearingNext (#1939),
    // which reads the stop text out of the facts the watchdog builds: that text is the
    // party-wide one, handed over before the verdict is asked.
    std::size_t const facts = watchdog.find("facts.stopReason = stopReason;");
    std::size_t const verdict = watchdog.find("FamilyClearingNext(");
    if (facts == std::string::npos || verdict == std::string::npos || facts > verdict)
        return Fail("the movement measure takes the party-wide stop text");

    std::size_t const proof = watchdog.find("FamilyClearingEndNext(");
    if (proof == std::string::npos)
        return Fail("the watchdog still asks whether the module's stop proves a clear");
    std::size_t const endRead = watchdog.rfind("PartyBrainStopReason(leader, states)", proof);
    std::size_t const skipRefused = watchdog.rfind("coord.clearSkipRefused = true;", proof);
    if (endRead == std::string::npos || skipRefused == std::string::npos || endRead < skipRefused)
        return Fail("the clear proof reads the party's stop text again after the refused skip");

    return EXIT_SUCCESS;
}
