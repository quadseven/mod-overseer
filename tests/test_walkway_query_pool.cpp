/*
 * The walkway search reaches Lothos from inside the mountain (#1557).
 *
 * Live on the dev realm, 2026-11-28 to 2026-11-30: every Molten Core order
 * formed and went to ASSEMBLE, and the head never reached the door. Walkers came
 * down the ramps to about z 233, 190 to 200 yards from Lothos, and were then
 * refused every bearing, poll after poll, until the order was taken back.
 *
 * The walkway leg searched with the map's shared query, which the core builds
 * with 1024 nodes. Replayed over the shipped v20 tiles, 1256 of the 1296
 * connected start polygons in that ring ran out of nodes, so the corridor ended
 * short of Lothos and the leg was refused. With 4096 nodes every one of them
 * routes; with 8192 every connected start out to 450 yards does, and 348 of
 * those need a corridor longer than 256 polygons.
 *
 * This pins the sizes and the reason the log gives for a refused search.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstring>

namespace W = OverseerDecisions::MoltenCoreWalkway;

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

bool Says(char const* got, char const* want)
{
    return got && std::strstr(got, want) != nullptr;
}
}

int main()
{
    Check("the walkway search has more nodes than the map's shared query",
          W::QUERY_NODES > W::SHARED_QUERY_NODES);
    Check("the shared query is the core's 1024 nodes", W::SHARED_QUERY_NODES == 1024);
    Check("the pool covers every connected start out to 450 yards (8192 measured)",
          W::QUERY_NODES >= 8192);
    Check("the corridor holds more than 256 polygons", W::MAX_CORRIDOR_POLYS > 256);

    using OverseerDecisions::WalkwayCorridorRefusal;
    Check("a corridor that ends on the aim is a route",
          std::strcmp(WalkwayCorridorRefusal(false, false, false, true), "") == 0);
    Check("a full corridor is still a route when Detour flags a short buffer elsewhere",
          std::strcmp(WalkwayCorridorRefusal(false, false, true, true), "") == 0);
    Check("a search that ran out of nodes says so",
          Says(WalkwayCorridorRefusal(false, true, false, false), "ran out of nodes"));
    Check("a corridor cut by the buffer says so",
          Says(WalkwayCorridorRefusal(false, false, true, false), "longer than"));
    Check("no corridor at all says so",
          Says(WalkwayCorridorRefusal(false, false, false, false), "no corridor"));
    Check("a failed search says so",
          Says(WalkwayCorridorRefusal(true, false, false, false), "failed"));

    if (failures == 0)
        std::printf("test_walkway_query_pool: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
