/*
 * Which sustained raw-terrain mismatches are worth reporting (#1604).
 *
 * The readings are the module's own, from the dev realm log of 2026-11-30:
 * every place that repeated had a local navmesh polygon and a floor within
 * half a yard of the character, which was not falling, under a raw terrain
 * height 80 to 280 yards above it. That is a character on a floor under a
 * ridge or a cave roof, not one below the world.
 *
 * The #1775 fix stopped those floor and polygon cases. The live read of
 * 2026-12-07 and 2026-12-08 then found the same place B still reporting with
 * no floor and no polygon but `falling no`: the #725 layered-ground case. The
 * character is not below the world either; the movement reading itself says
 * it is standing on something the height probes do not see. Only a measured
 * fall (or a reading whose movement was never measured) is still worth saying.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>

using OverseerDecisions::TerrainMismatchReportIsWarranted;
using OverseerDecisions::TerrainReading;

namespace
{

int failures = 0;
constexpr float REACH = 2.0f;

void Check(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %d wanted %d\n", what, got, want);
    ++failures;
}

TerrainReading At(float x, float y, float z, float terrainZ)
{
    TerrainReading r;
    r.mapId = 0;
    r.x = x;
    r.y = y;
    r.z = z;
    r.onOpenMap = true;
    r.terrainValid = true;
    r.terrainZ = terrainZ;
    r.movementMeasured = true;
    r.falling = false;
    return r;
}

void PlaceAIsAFloorUnderARidge()
{
    TerrainReading r = At(2822.6f, -2542.4f, 81.6f, 164.0f);
    r.surfaceValid = true;
    r.surfaceAboveZ = 91.4f;
    r.hasLocalNavmesh = true;
    r.floorBelowValid = true;
    r.floorBelowZ = 81.6f;
    Check("place A, polygon and a floor at the feet", TerrainMismatchReportIsWarranted(r, REACH), false);
}

void PlaceBIsAFloorUnderARidge()
{
    TerrainReading r = At(-7353.6f, -2271.6f, 237.6f, 372.7f);
    r.surfaceValid = true;
    r.surfaceAboveZ = 246.5f;
    r.hasLocalNavmesh = true;
    r.floorBelowValid = true;
    r.floorBelowZ = 237.6f;
    Check("place B, polygon and a floor at the feet", TerrainMismatchReportIsWarranted(r, REACH), false);

    // A polygon alone is ground, as the recovery step already says.
    TerrainReading polygonOnly = At(-7443.8f, -2195.3f, 168.7f, 238.0f);
    polygonOnly.hasLocalNavmesh = true;
    Check("place B, a polygon and no floor in reach", TerrainMismatchReportIsWarranted(polygonOnly, REACH), false);

    // A floor alone within the stride is ground too.
    TerrainReading floorOnly = At(-6613.0f, -722.9f, 256.6f, 333.3f);
    floorOnly.floorBelowValid = true;
    floorOnly.floorBelowZ = 256.6f;
    Check("a floor at the feet and no polygon", TerrainMismatchReportIsWarranted(floorOnly, REACH), false);
}

void WhatIsNotGroundStaysReported()
{
    TerrainReading fall = At(2343.7f, -3065.2f, 182.1f, 204.2f);
    fall.surfaceValid = true;
    fall.surfaceAboveZ = 204.2f;
    fall.falling = true;
    Check("no polygon, no floor, falling", TerrainMismatchReportIsWarranted(fall, REACH), true);

    // The live place B repeat the wow-prover named on 2026-12-07: no surface,
    // no polygon, no floor, not falling. #725 says the character is held up by
    // layered geometry the probes cannot see, not below the world, and the
    // recovery step already answers NotFalling for it.
    TerrainReading livePlaceB = At(-6973.0f, -2212.6f, 225.2f, 322.8f);
    Check("live place B, no ground found, not falling", TerrainMismatchReportIsWarranted(livePlaceB, REACH), false);

    // The 2026-12-08 box placement, whose overhead surface is the raw terrain
    // itself and whose character walked a 242-yard catch-up on this reading.
    TerrainReading livePlaceBWithSurface = At(-7324.3f, -2077.3f, 310.9f, 346.8f);
    livePlaceBWithSurface.surfaceValid = true;
    livePlaceBWithSurface.surfaceAboveZ = 346.8f;
    Check("live place B, a surface but no ground, not falling", TerrainMismatchReportIsWarranted(livePlaceBWithSurface, REACH), false);

    // Not proven to be ground: nothing found it, but the character is not
    // falling, which is the same #725 answer. Reported before this change.
    TerrainReading layered = At(-6366.4f, -1388.3f, 144.8f, 360.8f);
    Check("no polygon, no floor, not falling", TerrainMismatchReportIsWarranted(layered, REACH), false);

    // A floor a long way down is not the floor under the feet. The character
    // is not falling, so something above it is holding it up.
    TerrainReading farFloor = At(-6547.5f, -1383.9f, 128.7f, 342.2f);
    farFloor.floorBelowValid = true;
    farFloor.floorBelowZ = 100.f;
    Check("a floor 28 yards down, not falling", TerrainMismatchReportIsWarranted(farFloor, REACH), false);

    // A polygon whose footing fan refused every bearing is not ground to the
    // recovery step, but the character is still not falling, so the recovery
    // step says NotFalling rather than below the world.
    TerrainReading pocket = At(-5035.4f, -1150.9f, 505.3f, 629.1f);
    pocket.hasLocalNavmesh = true;
    pocket.footingHolds = false;
    pocket.floorBelowValid = true;
    pocket.floorBelowZ = 508.9f;
    Check("a polygon the fan refuses and a floor 3.6 yards off, not falling", TerrainMismatchReportIsWarranted(pocket, REACH), false);
}

void ARealFallOrAnUnmeasuredReadingStaysReported()
{
    // The same live place with a measured fall is a real below-world reading
    // even though no surface is in reach.
    TerrainReading fallNoSurface = At(-6973.0f, -2212.6f, 225.2f, 322.8f);
    fallNoSurface.falling = true;
    Check("live place B, falling with no surface", TerrainMismatchReportIsWarranted(fallNoSurface, REACH), true);

    // A missing movement measurement must not buy silence: the module cannot
    // say the character is standing on something when nothing measured it.
    TerrainReading unmeasured = At(-6973.0f, -2212.6f, 225.2f, 322.8f);
    unmeasured.movementMeasured = false;
    Check("no polygon, no floor, movement not measured", TerrainMismatchReportIsWarranted(unmeasured, REACH), true);
}

}  // namespace

int main()
{
    PlaceAIsAFloorUnderARidge();
    PlaceBIsAFloorUnderARidge();
    WhatIsNotGroundStaysReported();
    ARealFallOrAnUnmeasuredReadingStaysReported();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("only a measured fall is reported below the world\n");
    return EXIT_SUCCESS;
}
