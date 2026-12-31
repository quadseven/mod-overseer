// Both walks that follow a surveyed road ask for a whole path first.

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace
{
int failures = 0;
void Check(bool ok, char const* what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++failures;
}

std::string ReadAll(char const* path)
{
    std::ifstream in(path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// From `from` up to the next `to`.
std::string Between(std::string const& text, std::string const& from, std::string const& to)
{
    std::size_t const begin = text.find(from);
    if (begin == std::string::npos)
        return "";
    std::size_t const end = text.find(to, begin + from.size());
    return end == std::string::npos ? "" : text.substr(begin, end - begin);
}

bool Has(std::string const& text, char const* needle)
{
    return text.find(needle) != std::string::npos;
}
}  // namespace

int main()
{
    std::string const source = ReadAll("src/mod_overseer.cpp");
    Check(!source.empty(), "the adapter source is readable");

    std::string const road = Between(source, "static bool RoadStep(", "\n    }\n");
    std::size_t const whole = road.find("FurthestWholeRoadAim(");
    std::size_t const older = road.find("GroundedStep(bot, leg, step, &how)");
    Check(whole != std::string::npos && older != std::string::npos && whole < older,
          "the whole path is asked for before the older rules");
    Check(Has(road, "StockPathWalks(bot, point.x, point.y, point.z)"),
          "whole means the mover's own path is finished and ends where asked");
    Check(Has(road, "!state.routeIsMeasured") && Has(road, "!bot->GetMap()->Instanceable()"),
          "a measured corridor and an instance keep their own rules");
    std::size_t const back = road.find("NearestWholeRoadBehind(");
    Check(back != std::string::npos && whole < back && back < older,
          "the way back to the road is asked after the way ahead and before the older rules");
    Check(!Has(road, "Teleport"), "and it is walked");
    Check(Has(road, "SayNoWholeRoadPath("), "a walk without a whole path names the rule it goes by");

    Check(Has(source, "moverEntry || RoadStep(bot, pos, leg, state, name, aimAt);"),
          "the travel drive steps by it");
    std::string const far = Between(source, "static bool MailWalkLegStep(", "\n    }\n");
    Check(Has(far, "surveyed ? RoadStep(who, destination, toward, ev.travel, ev.character, step)"),
          "and so does a far walk");

    if (failures)
        std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
