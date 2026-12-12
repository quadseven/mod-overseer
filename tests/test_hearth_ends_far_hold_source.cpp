/*
 * A HEARTH THAT LANDS ENDS A MEMBER'S TOO-FAR HOLD (wow-overseer#3183).
 *
 * A follower past CATCH_UP_FOOT_LIMIT_YARDS is held where it stands under the
 * "wait for leader" verb until its leader comes within the line, or until the
 * hold's fifteen-minute retry. The strand-hearth escalation in the app asks the
 * member to use its stone precisely because the spot it is stuck on has no
 * flight that carries it; its bind is a town where a flight can. But the hold
 * was placed on the distance from the OLD spot, and nothing lifted it when the
 * hearth landed, so the member stood still at its bind until the retry while
 * the flight it was sent home for was never asked for. Measured live: the
 * member "had not moved more than 10 yards in over 5 minutes" and the far hold
 * lifted only when it was "due to judge the leg again", about nine minutes
 * after the hearth.
 *
 * The module already ends the far hold for the hearth it casts itself off a
 * lethal leg, because a landed hearth invalidates a hold placed on the ground
 * it left. This pins the same order at the shared hearth verdict: on Arrived,
 * ResolveHearthChecks ends the far hold before the next party poll re-judges
 * the catch-up leg from the bind.
 */

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace
{
int failures = 0;

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

std::string ReadSource()
{
    std::ifstream file("src/mod_overseer.cpp");
    return std::string(std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>());
}

std::string Between(std::string const& source, std::string const& start,
                    std::string const& end)
{
    std::string::size_type first = source.find(start);
    if (first == std::string::npos)
        return {};
    first += start.size();
    std::string::size_type last = source.find(end, first);
    return last == std::string::npos ? std::string() : source.substr(first, last - first);
}
}

int main()
{
    std::string const source = ReadSource();
    Check("source is readable", !source.empty());

    std::string const arrived =
        Between(source, "case HearthOutcome::Arrived:",
                "case HearthOutcome::Stayed:");
    Check("the Arrived branch of ResolveHearthChecks is found", !arrived.empty());
    Check("a landed hearth ends the far hold for the member that hearthed",
          arrived.find("EndFarHold(check.targetName,") != std::string::npos);
    Check("the release names the ticket it answers",
          arrived.find("#3183") != std::string::npos);

    // The release must be the far-hold helper, not a bare ReleaseHold for the
    // hearth hold that the row already takes off above the switch.
    std::string const helper =
        Between(source, "void EndFarHold(std::string const& name, char const* why)",
                "\n    }\n");
    Check("EndFarHold releases the member under the far-hold verb",
          helper.find("FAR_HOLD_VERB") != std::string::npos);

    return failures ? 1 : 0;
}
