/*
 * The room a mage's portal into Stormwind lands in (#2077).
 *
 * The room is an island in the navmesh: nothing joins its floor to the city, and
 * the way out is the game's own gate, area trigger 702, which sets a player down
 * on top of the Wizard's Sanctum. A walk that starts in the room with an aim
 * outside it goes to the gate first.
 *
 * The places are the shipped world's: the portal's landing, the gate, the gate's
 * target, and the two spots at the room's edge where a walk stopped.
 *
 * Compiles against the pure decision file and nothing from AzerothCore.
 */

#include "overseer_decisions.h"

#include <cstdio>

namespace D = OverseerDecisions;
using Step = D::PortalRoomStep;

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

// The auctioneer in the Trade District, as an aim out in the city.
constexpr float CITY_X = -8815.2f, CITY_Y = 652.9f, CITY_Z = 94.9f;

Step From(float x, float y, float z, unsigned reports = 0)
{
    return D::PortalRoomStepFor(0, x, y, z, CITY_X, CITY_Y, CITY_Z, reports);
}

void AWalkOutOfTheRoomGoesToTheGate()
{
    Check("the portal's landing walks to the gate", From(-8999.7f, 865.3f, 29.6f) == Step::Walk);
    Check("the room's edge walks to the gate", From(-8980.0f, 846.0f, 31.0f) == Step::Walk);
    Check("a spot past the edge walks back to the gate",
          From(-8975.9f, 838.1f, 32.9f) == Step::Walk);
    Check("the other spot past the edge does too", From(-8982.5f, 837.0f, 32.3f) == Step::Walk);
}

void AtTheGateItIsReported()
{
    Check("in the gate it is reported", From(-9023.3f, 892.4f, 29.5f) == Step::Report);
    Check("four yards beside it, still inside its reach",
          From(-9019.3f, 892.4f, 29.6f) == Step::Report);
    Check("ten yards off it is not reported yet", From(-9013.3f, 892.4f, 29.6f) == Step::Walk);
}

void AGateThatDoesNotTakeItIsGivenUp()
{
    Check("the fifth report is still made", From(-9023.3f, 892.4f, 29.5f, 4) == Step::Report);
    Check("after five reports in the room the errand is given up",
          From(-9023.3f, 892.4f, 29.5f, 5) == Step::GiveUp);
    Check("whoever left the room is not held to its count",
          From(-9015.8f, 874.9f, 148.6f, 5) == Step::None);
}

void NobodyElseIsSentThere()
{
    Check("the tower's top, where the gate leads, walks on",
          From(-9015.8f, 874.9f, 148.6f) == Step::None);
    Check("the city walks on", From(-8867.8f, 673.7f, 98.0f) == Step::None);
    Check("the city's gate walks on", From(-8982.0f, 397.0f, 76.0f) == Step::None);
    Check("the same numbers on another map are another place",
          D::PortalRoomStepFor(1, -8999.7f, 865.3f, 29.6f, CITY_X, CITY_Y, CITY_Z, 0) ==
              Step::None);
    Check("an aim inside the room stays in the room",
          D::PortalRoomStepFor(0, -8999.7f, 865.3f, 29.6f, -9017.4f, 886.3f, 29.6f, 0) ==
              Step::None);
    Check("an aim on the tower above it is outside the room",
          D::PortalRoomStepFor(0, -8999.7f, 865.3f, 29.6f, -9015.8f, 874.9f, 148.6f, 0) ==
              Step::Walk);
}

}  // namespace

int main()
{
    AWalkOutOfTheRoomGoesToTheGate();
    AtTheGateItIsReported();
    AGateThatDoesNotTakeItIsGivenUp();
    NobodyElseIsSentThere();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("test_portal_room_gate: all passed\n");
    return 0;
}
