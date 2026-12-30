// The adapter's half of FetchEarnsARest (wow-overseer#3183): the fetch is marked
// only where the leader was granted to it, and the one end reads that mark.

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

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

std::size_t Count(std::string const& text, std::string const& word)
{
    std::size_t n = 0;
    for (auto at = text.find(word); at != std::string::npos; at = text.find(word, at + 1))
        ++n;
    return n;
}

}  // namespace

int main()
{
    std::ifstream input("src/mod_overseer.cpp");
    std::string const source((std::istreambuf_iterator<char>(input)), {});
    std::string const mark = "fetch.heldLeader = true;";

    auto const end = source.find("    void EndFetch(");
    auto const endOf = source.find("\n    }\n", end);
    auto const drive = source.find("    void DriveFetch(");
    auto const driveOf = source.find("\n    }\n", drive);
    Check("both functions are there", end != std::string::npos && drive != std::string::npos);
    if (failures)
        return 1;
    std::string const ends = source.substr(end, endOf - end);
    std::string const drives = source.substr(drive, driveOf - drive);

    auto const asks = ends.find(
        "FetchEarnsARest(\n            it->second.heldLeader, FamilyOnADungeonRun(family) || "
        "FamilyCrossing(family))");
    auto const erases = ends.find("_fetches.erase(it);");
    auto const rests = ends.find("if (rests)\n            _fetchStandDown[target] =");
    Check("the end asks for the mark and for a run under way", asks != std::string::npos);
    Check("the end reads the mark before the fetch is gone, and rests only on it",
          asks < erases && erases < rests && rests != std::string::npos);
    Check("nothing else starts a rest", Count(source, "_fetchStandDown[") == 1);

    // Running: after the refused ask has returned. New: after both refusals.
    auto const refused = drives.find("fetch.deferredSaid = true;\n                }");
    auto const running = drives.find(mark);
    auto const pick = drives.find("OverseerDecisions::PickFetchTarget(candidates");
    auto const ask = drives.find("if (!AskForLeader(leaderName", pick);
    auto const fresh = drives.find(mark, pick);
    auto const goes = drives.find("goes back for '{}', which is", pick);
    Check("marked where the leader was granted, and only there",
          Count(source, mark) == 2 && refused < running && running < pick && ask < fresh &&
              fresh < goes && goes != std::string::npos);
    Check("a new fetch starts unmarked",
          source.find("bool heldLeader{false};") != std::string::npos);

    if (!failures)
        std::cout << "ok\n";
    return failures ? 1 : 0;
}
