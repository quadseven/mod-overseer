// A walk's row says on which leg it ended and where (#1961).
//
// The way to the gryphon is judged in legs before the walk, and a refusal names the
// leg that failed. A walk that set off and failed on the way named only the yards
// that were left, so nobody could look at the ground it stood on.
#include "overseer_decisions.h"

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

std::string Between(std::string const& source, std::string const& start, std::string const& end)
{
    std::string::size_type const first = source.find(start);
    if (first == std::string::npos)
        return {};
    std::string::size_type const last = source.find(end, first + start.size());
    return last == std::string::npos ? std::string() : source.substr(first, last - first);
}

void TheRowsWords()
{
    using OverseerDecisions::MailWalkPoint;
    using OverseerDecisions::WalkEndJson;
    MailWalkPoint const place{2200.5f, -5800.25f, 120.f};
    Check("the leg and the place",
          WalkEndJson(49, true, place) ==
              ",\"ended_at\":{\"leg\":49,\"x\":2200.5,\"y\":-5800.25,\"z\":120}");
    Check("a walk that had no leg ended nowhere", WalkEndJson(0, true, place).empty());
    Check("nor does one that was never seen", WalkEndJson(3, false, place).empty());
}

void TheAdapterKeepsThePlace()
{
    std::ifstream file("src/mod_overseer.cpp");
    std::string const source{std::istreambuf_iterator<char>(file),
                             std::istreambuf_iterator<char>()};
    std::string const json = Between(source, "static std::string MailWalkJson(", "\n    }\n");
    Check("each walk's row carries it",
          json.find("D::WalkEndJson(ev.legs, ev.placeKnown, ev.place)") != std::string::npos);
    // Read on every poll while the walker is on the walk's map, before the walk is judged.
    std::string const poll =
        Between(source, "void ResolveMailWalks(", "bool walkedOnRoute = false;");
    std::string::size_type const here = poll.find("if (facts.present && facts.sameMap)");
    std::string::size_type const kept = poll.find("ev.place = {bot->GetPositionX(), "
                                                  "bot->GetPositionY(), bot->GetPositionZ()};");
    Check("the place is the walker's own at the last poll",
          here != std::string::npos && kept != std::string::npos && here < kept &&
              poll.find("ev.placeKnown = true;") != std::string::npos);
}
}  // namespace

int main()
{
    TheRowsWords();
    TheAdapterKeepsThePlace();
    if (!failures)
        std::printf("a walk's row says on which leg it ended and where\n");
    return failures ? 1 : 0;
}
