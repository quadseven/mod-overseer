/*
 * The cross-to-map row asks the death knight's origin before it prices a
 * route (#1815, #1845).
 *
 * The decision is proved in test_cross_to_map.cpp: a death knight in the
 * Scarlet Enclave (map 609) with no priced route is refused with the quest
 * exit instead of the generic no-route wording, and that refusal is not
 * retryable. What only the adapter can get wrong is whether the gate ever
 * SEES the origin map, whether the quest-exit wording survives the bridge's
 * priced detail, and whether a refused row starts a crossing anyway.
 *
 * WHY THIS IS PINNED AS TEXT. The fix lives in one assignment in
 * DoCrossToMap. Without it facts.originMap keeps its default 0, CrossGate
 * cannot tell a death knight from anyone else, and the row silently goes
 * back to "no transport the module knows sails..." - the exact symptom on
 * the ticket. A decision test cannot catch a missing adapter assignment.
 *
 * It bites: against the deployed overseer pin fe0ca8f (the parent of #1845)
 * the origin check fails, and the other checks pass there, which is what a
 * contract for this wiring should say. Pass the source file as argv[1] to
 * run it against a copy from another commit.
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

std::string ReadSource(char const* path)
{
    std::ifstream file(path);
    return std::string(std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>());
}

// The text from `start` up to the next `end` after it.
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

}  // namespace

int main(int argc, char** argv)
{
    char const* const path = argc > 1 ? argv[1] : "src/mod_overseer.cpp";
    std::string const source = ReadSource(path);
    Check("source is readable", !source.empty());

    std::string const row =
        Between(source, "char const* DoCrossToMap(",
                "\n    // EVERY STRANDED MEMBER'S OWN CROSSING");
    Check("DoCrossToMap is found", !row.empty());

    // THE ORIGIN REACHES THE GATE. This is the assignment #1845 added; without
    // it CrossGate cannot answer for map 609.
    std::string::size_type const origin =
        row.find("facts.originMap = who->GetMapId();");
    std::string::size_type const gate =
        row.find("if (char const* wall = D::CrossGate(facts); *wall)");
    Check("the adapter reads the character's map into facts.originMap",
          origin != std::string::npos);
    Check("the map is read before the gate is asked",
          origin != std::string::npos && gate != std::string::npos && origin < gate);

    // THE DEATH KNIGHT'S WALL KEEPS ITS OWN WORDS. The priced detail is a
    // bridge detail for the generic no-route literal only; substituting it for
    // every wall would replace the quest-exit sentence with the old generic
    // text the ticket complains about.
    std::string::size_type const guarded =
        row.find("if (std::string(wall) == D::CrossRefusal::NoRoute && "
                 "!routeDetails.empty())");
    std::string::size_type const priced = row.find("return refuseWith(wall, routeDetails);");
    std::string::size_type const plain = row.find("return refuse(wall);");
    Check("the priced detail is guarded by the generic no-route literal",
          guarded != std::string::npos);
    Check("a generic wall uses the priced detail",
          priced != std::string::npos && guarded != std::string::npos && guarded < priced);
    Check("every other wall is returned as its own reason",
          plain != std::string::npos && priced != std::string::npos && priced < plain);

    // A REFUSED ROW STARTS NOTHING. The gate returns before the LoneCrossing
    // memo exists, so there is no job to drive and no half-started crossing to
    // end on the next poll.
    std::string::size_type const started = row.find("LoneCrossing started;");
    std::string::size_type const memo = row.find("_loneCrossings[name] = started;");
    Check("the crossing memo comes after the gate",
          gate != std::string::npos && started != std::string::npos && gate < started);
    Check("the memo is stored only on the verifying path",
          started != std::string::npos && memo != std::string::npos && started < memo);

    // TIME FOR ONE MORE SHIP. A row has two clocks, its own and the crossing's that
    // starts at the walk; the second must not end what the first has let go on.
    std::string const clock =
        Between(source, "bool StepCrossJobClock(", "\n    }\n");
    Check("a row's clock asks where the last poll read it",
          clock.find("D::CrossClockEnds(now - memo.jobStart, CROSSING_BACKSTOP_SECONDS, "
                     "memo.jobPlace.leg)") != std::string::npos);
    std::string const drive =
        Between(source, "void DriveLoneCrossing(", "route.world.leaderWaitSeconds");
    Check("the crossing's clock leaves a row to its own",
          drive.find("if (!memo.jobRow && memo.crossingSince &&") != std::string::npos &&
              drive.find("route.world.overdue = true;") != std::string::npos);

    // THE SECOND BOAT HAS A MAP OR IT HAS NONE. The island's boat comes first and
    // the map the row asked for after it. Map 0 is the Eastern Kingdoms: kept as a
    // number with 0 for "none", a row to them ended as arrived at Auberdine.
    Check("no map number stands for a crossing without a second leg",
          source.find("std::optional<uint32> thenMap;") != std::string::npos);
    Check("a row from the island keeps the map it asked for, whatever its number",
          row.find("if (island.first)\n            started.thenMap = request.map;") !=
              std::string::npos);
    std::string const second =
        Between(source, "void BeginSecondCrossingLeg(", "\n    }\n");
    Check("the second leg takes that map and leaves none behind",
          second.find("uint32 const then = *memo.thenMap;") != std::string::npos &&
              second.find("memo.thenMap.reset();") != std::string::npos);

    return failures ? 1 : 0;
}
