/*
 * Pins the wiring of the EXIT route's lethal-liquid sampling
 * (wow-overseer#3283): NavmeshExitRoute fills legCrossesLethal from SurfaceAt
 * before it asks ExitRouteWithoutSurvey, and does so inside the planner, not
 * in a per-poll path. Run from the repository root.
 */

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

int main()
{
    std::ifstream file("src/mod_overseer.cpp");
    std::string const source((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());
    auto const start = source.find("static bool NavmeshExitRoute(");
    auto const end = source.find("static void SayDangerZones(", start);
    std::string const body =
        (start == std::string::npos || end == std::string::npos) ? std::string()
                                                                 : source.substr(start, end - start);
    int failures = 0;
    auto check = [&](char const* what, std::string const& needle)
    {
        if (body.find(needle) == std::string::npos)
        {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    };
    check("function found", "ExitRouteWithoutSurvey");
    check("legs are sampled", "RouteCrossesLethalLiquid(");
    check("with the adapter's liquid probe", "SurfaceAt(bot, x, y, from, out, &lethal)");
    check("result reaches the decision", "reading.legCrossesLethal =");
    auto const sample = body.find("reading.legCrossesLethal =");
    auto const decide = body.find("ExitRouteWithoutSurvey(false");
    if (sample == std::string::npos || decide == std::string::npos || sample > decide)
    {
        std::puts("FAIL the sample is taken before the decision");
        ++failures;
    }
    return failures ? 1 : 0;
}
