/*
 * Source contract for #1907, whose rules test_split_member_regroups.cpp
 * proves. What only the adapter can get wrong:
 *
 *  - the fetch marks a member whose fetch ended at the foot limit, forgets the
 *    mark once the member is read inside the gathered line or a fetch gathers
 *    it, and asks FetchNeedsGathering with the mark when it starts a fetch;
 *  - the roam poll reads the member's distance from its leader on the same map
 *    and hands the pure rule the gathered line and the foot limit, before the
 *    refusal is asked.
 */

#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int failures = 0;

void Check(bool ok, char const* what)
{
    if (!ok)
    {
        std::cerr << "FAIL " << what << "\n";
        ++failures;
    }
}

// The text from `signature` to the next member function at class indentation.
std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find("\n    }\n", start);
    return text.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool Has(std::string const& text, char const* needle)
{
    return text.find(needle) != std::string::npos;
}

bool Before(std::string const& text, char const* first, char const* second)
{
    std::size_t const a = text.find(first);
    std::size_t const b = text.find(second);
    return a != std::string::npos && b != std::string::npos && a < b;
}
}  // namespace

int main()
{
    std::ifstream input("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(input)), {});

    std::string const fetch = Body(text, "    void DriveFetch(");
    Check(!fetch.empty(), "DriveFetch exists");
    Check(Has(fetch, "if (facts.targetNeedsGathering || facts.targetHeldOffLethalLeg)\n"
                     "                        _fetchEndedAtFootLimit.erase(fetch.target);\n"
                     "                    else\n"
                     "                        _fetchEndedAtFootLimit.insert(fetch.target);"),
          "a fetch that arrives at the foot limit marks its member, one that gathers clears it");
    Check(Before(fetch, "_fetchEndedAtFootLimit.insert(fetch.target);",
                 "case OverseerDecisions::FetchStep::GiveUp:"),
          "and only on the Arrived step");
    Check(Has(fetch, "if (member.sameMap && member.yards <= FOLLOW_CATCH_UP_YARDS)\n"
                     "                _fetchEndedAtFootLimit.erase(member.name);"),
          "a member read inside the gathered line is no longer a repeat");
    Check(Has(fetch, "bool const repeat = _fetchEndedAtFootLimit.count(pick) != 0;") &&
              Has(fetch, "fetch.needsGathering = OverseerDecisions::FetchNeedsGathering(held, "
                         "repeat);"),
          "a new fetch asks the pure rule with the mark");
    Check(!Has(fetch, "fetch.needsGathering = !held;"), "and nothing else sets it");

    std::string const roam = Body(text, "    void RefreshIndividualRoams(");
    Check(!roam.empty(), "RefreshIndividualRoams exists");
    Check(Has(roam, "if (leader && leader != bot && !facts.apartFromLeader)\n"
                    "                    facts.leaderYards = bot->GetDistance2d(leader);"),
          "the roam reads the distance to its leader on the same map only");
    Check(Has(roam, "facts.holdsGrant = _individualRoams.count(name) != 0;") &&
              Has(roam, "facts.grantYards = FOLLOW_CATCH_UP_YARDS;") &&
              Has(roam, "facts.keepYards = CATCH_UP_FOOT_LIMIT_YARDS;"),
          "granted inside the gathered line, kept to the foot limit");
    Check(Before(roam, "facts.keepYards = CATCH_UP_FOOT_LIMIT_YARDS;",
                 "OverseerDecisions::IndividualRoamRefusal(facts)"),
          "and read before the refusal is asked");

    if (failures)
    {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "test_split_member_regroups_source: ok\n";
    return 0;
}
