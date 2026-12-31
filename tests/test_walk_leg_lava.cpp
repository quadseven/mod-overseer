/*
 * A walk's leg never leads through lava (#1573). The leg is a measured one: a
 * vendor walk was handed 250 straight yards across the lake under Blackrock
 * Mountain, and the character died in it 23 seconds later. Run from the
 * repository root.
 */

#include "../src/overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace OverseerDecisions;

namespace
{
int failures = 0;
void Check(char const* what, bool held)
{
    std::printf("%s %s\n", held ? "ok  " : "FAIL", what);
    failures += !held;
}

// The lake as the realm measures it: its surface at 169, its bed at 163, and a
// bridge over it at 190. Below the bed the probe finds nothing.
bool Lake(float x, float y, float from, float& out, bool& lethal)
{
    lethal = false;
    if (from >= 190.f && y > -905.f && y < -895.f)
    {
        out = 190.f;
        return true;
    }
    bool const inLake = x > -7645.f && x < -7495.f && y > -1000.f && y < -870.f;
    if (inLake && from < 163.f)
        return false;
    out = inLake ? 169.f : from - 10.f;
    lethal = inLake;
    return true;
}

bool Crosses(std::vector<RoutePoint> const& way)
{
    return RouteCrossesLethalLiquid(way, 4.f, 10.f, Lake);
}

std::string Between(std::string const& text, char const* from, char const* to)
{
    std::size_t const start = text.find(from);
    std::size_t const end = start == std::string::npos ? start : text.find(to, start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}
}

int main()
{
    RoutePoint const feet{-7733.1f, -859.3f, 140.9f};
    RoutePoint const step{-7491.9f, -925.0f, 168.4f};
    std::vector<RoutePoint> const drawn{feet, step};

    Check("the measured leg is a drawn line and is refused",
          Crosses(WayTheMoverTakes(feet, step, drawn, true)));
    Check("so it is when the core says there is no path",
          Crosses(WayTheMoverTakes(feet, step, {feet, {-7733.f, -700.f, 141.f}, step}, false)));
    Check("a path over the bed of the lake is refused",
          Crosses(WayTheMoverTakes(
              feet, step, {feet, {-7640.f, -890.f, 163.f}, {-7500.f, -920.f, 163.f}, step}, true)));

    std::vector<RoutePoint> const round{
        feet, {-7733.f, -860.f, 170.f}, {-7480.f, -860.f, 170.f}, {-7480.f, -925.f, 170.f}, step};
    Check("a path round the lake is the way taken, not the line",
          WayTheMoverTakes(feet, step, round, true).size() == round.size());
    Check("and it is walked", !Crosses(WayTheMoverTakes(feet, step, round, true)));
    Check("a bridge over the lake is walked",
          !Crosses({{-7700.f, -900.f, 190.f}, {-7450.f, -900.f, 190.f}}));
    Check("a character in the lake may leave it",
          !Crosses({{-7600.f, -880.f, 163.f}, {-7600.f, -860.f, 170.f}}));

    std::ifstream file("src/mod_overseer.cpp");
    std::string const source((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());
    std::string const leg = Between(source, "static bool MailWalkLegStep(", "\n    }\n");
    std::size_t asked = 0;
    for (std::size_t at = leg.find("!WalkLegCrossesLava(who, step)"); at != std::string::npos;
         at = leg.find("!WalkLegCrossesLava(who, step)", at + 1))
        ++asked;
    Check("both rules that hand over a long leg are asked", asked == 2);
    Check("the core's own way is what is asked about",
          Between(source, "static bool WalkLegCrossesLava(", "\n    }\n")
                  .find("D::WayTheMoverTakes(") != std::string::npos);
    return failures ? 1 : 0;
}
