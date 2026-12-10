/*
 * Source contract: the family clearing watchdog sends `dc skip` to every living
 * member inside, not to the run's leader alone (#1749).
 *
 * The dungeon module acts on a skip only on its own elected leader, and any
 * other member answers true without skipping anything. The run's leader is the
 * family's head, which need not be that member, so a skip sent through the
 * head's AI alone read "accepted" while nothing was skipped, and the ladder
 * walked the party out with the obstacle never skipped.
 *
 * Who is asked and when the skip counts as taken are proved in
 * test_dungeon_clear_skip_recipients.cpp. This file pins only what the adapter
 * can get wrong: that the watchdog's skip goes through those two decisions and
 * not through the leader's AI.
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

    if (watchdog.find("leaderAI->DoSpecificAction(\"dc skip\"") != std::string::npos)
        return Fail("the watchdog sends 'dc skip' to the leader alone (#1749)");

    std::size_t const recipients =
        watchdog.find("OverseerDecisions::DungeonClearSkipRecipients(states, leader->GetName())");
    if (recipients == std::string::npos)
        return Fail("the watchdog asks DungeonClearSkipRecipients who gets the skip");

    std::size_t const send = watchdog.find("DoSpecificAction(\"dc skip\"", recipients);
    if (send == std::string::npos)
        return Fail("the skip is sent to each recipient");

    std::size_t const taken = watchdog.find("OverseerDecisions::DungeonClearSkipTaken(", send);
    std::size_t const refused = watchdog.find("coord.clearSkipRefused = true;", send);
    if (taken == std::string::npos || refused == std::string::npos || taken > refused)
        return Fail("the refused-skip rung reads DungeonClearSkipTaken over every answer");

    if (watchdog.find("DungeonBrainStallReason(leader)") != std::string::npos)
        return Fail("the watchdog reads the module's stall words from the leader alone");

    return EXIT_SUCCESS;
}
