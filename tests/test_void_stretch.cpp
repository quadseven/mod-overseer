// A foot walk across the recorded no-ground stretch is refused (#1534).
#include <cstdlib>
#include <iostream>
#include <vector>

#include "overseer_decisions.h"

using namespace OverseerDecisions;

static int failures = 0;
static void Check(bool ok, char const* what)
{
    if (!ok)
    {
        std::cerr << "FAIL: " << what << "\n";
        ++failures;
    }
}

int main()
{
    // The two recorded fall deaths are fixtures.
    float const ax = -8501.0f, ay = -820.0f, bx = -8216.0f, by = -562.0f;
    // A walk from Burning Steppes side to Stormwind side crossing the middle.
    Check(!VoidStretchRefusal(0, -8000.0f, -900.0f, -8700.0f, -500.0f, true).empty(),
          "a line across the stretch is refused");
    Check(!VoidStretchRefusal(0, ax, ay, -9000.0f, -1200.0f, true).empty(),
          "a line starting at a death point is refused");
    Check(!VoidStretchRefusal(0, -7000.0f, 0.0f, bx, by, true).empty(),
          "a line ending at a death point is refused");
    Check(VoidStretchRefusal(0, -8000.0f, -2500.0f, -9000.0f, -2500.0f, true).empty(),
          "a line far south of it is not refused");
    Check(VoidStretchRefusal(1, -8000.0f, -900.0f, -8700.0f, -500.0f, true).empty(),
          "another map is not refused");
    Check(VoidStretchRefusal(0, -8000.0f, -900.0f, -8700.0f, -500.0f, false).empty(),
          "a trip not on foot is not refused");

    // A walk with a planned way is judged by that way, not by the straight line.
    // From the Burning Steppes round by Redridge to Stormwind.
    std::vector<RoutePoint> const round = {{-7900.f, -1500.f, 130.f},
                                           {-8400.f, -2300.f, 140.f},
                                           {-9300.f, -2200.f, 65.f},
                                           {-9500.f, -500.f, 60.f},
                                           {-9000.f, 400.f, 90.f}};
    auto way = [](std::vector<RoutePoint> const& route, std::size_t at, bool onFoot = true)
    { return VoidStretchRefusalOnWay(0, -7752.f, -1448.f, route, at, -8637.f, 427.f, onFoot); };
    Check(!VoidStretchRefusal(0, -7752.f, -1448.f, -8637.f, 427.f, true).empty(),
          "the straight line of that walk crosses the stretch");
    Check(way(round, 0).empty(), "its way round does not, and is walked");
    Check(!way({}, 0).empty(), "with no way planned the straight line is refused as before");
    std::vector<RoutePoint> across = round;
    across[2] = {-8000.f, -900.f, 100.f};
    across[3] = {-8700.f, -500.f, 100.f};
    Check(!way(across, 0).empty(), "a way that itself crosses the stretch is refused");
    Check(!VoidStretchRefusalOnWay(0, -8000.f, -900.f, across, 3, -8637.f, 427.f, true).empty(),
          "the piece from the walker to its next point counts");
    Check(VoidStretchRefusalOnWay(0, -8700.f, -500.f, across, 4, -8637.f, 427.f, true).empty(),
          "a piece already walked does not");
    Check(!VoidStretchRefusalOnWay(0, -7752.f, -1448.f, {{-7900.f, -900.f, 130.f}}, 0, -8637.f,
                                   -427.f, true)
               .empty(),
          "nor is the last piece, from the way's end to the aim, left out");
    Check(way(across, 0, false).empty(), "a trip not on foot is not refused by its way");

    if (failures)
        return EXIT_FAILURE;
    std::cout << "void stretch: all checks passed\n";
    return EXIT_SUCCESS;
}
