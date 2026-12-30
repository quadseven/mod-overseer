/*
 * Teldrassil ride-to-stop: the berth approach has no step through the same-map
 * area trigger 527 (Darnassus canopy down to Rut'theran), so a ride to the
 * Auberdine stop stalls on the canopy. Two pieces of pure decision logic make
 * it work:
 *
 * 1. StepThroughAreaTrigger recognises a same-map teleport by position: the
 *    member now stands at the trigger's target, rather than requiring a map id
 *    change. (mod-overseer#1787)
 * 2. The ride-to-stop's first leg aims at that trigger when the member stands
 *    on the canopy (Darnassus zone 1657, or Teldrassil zone 141 above the
 *    Rut'theran level).
 *
 * Compiles against the pure decision file and nothing from AzerothCore.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <string>

namespace D = OverseerDecisions;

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

void ASameMapTriggerHopIsReadByPositionNotByMap()
{
    // Lands at the trigger's target: crossed.
    Check("landed at the target is crossed",
          D::SameMapTriggerLanded(8786.36f, 967.45f, 8786.36f, 967.45f));
    Check("a yard past the target is still crossed",
          D::SameMapTriggerLanded(8787.0f, 967.45f, 8786.36f, 967.45f));
    Check("five yards at the target is still crossed",
          D::SameMapTriggerLanded(8786.36f, 972.45f, 8786.36f, 967.45f));
    // Did not move: refused.
    Check("still on the canopy is refused",
          !D::SameMapTriggerLanded(9947.48f, 2630.04f, 8786.36f, 967.45f));
    Check("nowhere near the target is refused",
          !D::SameMapTriggerLanded(0.0f, 0.0f, 8786.36f, 967.45f));
}

void ARideFromTheCanopyGetsTheTriggerAsItsFirstLeg()
{
    // Darnassus is all canopy: always the trigger first.
    Check("Darnassus zone 1657 gets the trigger first leg",
          D::RideFirstLegIsCanopyTrigger(1657, 1318.0f, 30.0f));
    Check("Darnassus at sea level still gets the trigger first leg",
          D::RideFirstLegIsCanopyTrigger(1657, 30.0f, 30.0f));

    // Teldrassil: only above the Rut'theran (sea) level.
    Check("Teldrassil canopy above the stop gets the trigger first leg",
          D::RideFirstLegIsCanopyTrigger(141, 1318.0f, 30.0f));
    Check("Teldrassil at the Rut'theran level does not",
          !D::RideFirstLegIsCanopyTrigger(141, 30.0f, 30.0f));
    Check("Teldrassil just above the stop does not",
          !D::RideFirstLegIsCanopyTrigger(141, 30.0f + 100.0f, 30.0f));

    // Any other zone is not the canopy.
    Check("Eastern Kingdoms does not get the trigger first leg",
          !D::RideFirstLegIsCanopyTrigger(0, 1318.0f, 30.0f));
    Check("Kalimdor does not get the trigger first leg",
          !D::RideFirstLegIsCanopyTrigger(1, 1318.0f, 30.0f));
}

// The job's walk to the trigger. The trigger source is (9947.48, 2630.04); the
// three far distances are members read standing on the canopy on 2026-12-25
// (mod-overseer#1787), who timed out with the short step as their only mover.
// Knock at 5 yards (the adapter's arrival tolerance); the short step only
// within the far walk's 20 yard arrival plus 5, as on the berth leg.
void ACanopyMemberFarFromTheTriggerWalksThereRatherThanSteps()
{
    Check("962 yards out takes the far walk",
          D::CanopyTriggerLegFor(962.0f, 5.0f) == D::CanopyTriggerLeg::Walk);
    Check("1881 yards out takes the far walk",
          D::CanopyTriggerLegFor(1881.0f, 5.0f) == D::CanopyTriggerLeg::Walk);
    Check("just past 25 yards takes the far walk",
          D::CanopyTriggerLegFor(25.1f, 5.0f) == D::CanopyTriggerLeg::Walk);
    Check("25 yards takes the short step",
          D::CanopyTriggerLegFor(25.0f, 5.0f) == D::CanopyTriggerLeg::Step);
    Check("just past the knock tolerance takes the short step",
          D::CanopyTriggerLegFor(5.1f, 5.0f) == D::CanopyTriggerLeg::Step);
    Check("5 yards knocks",
          D::CanopyTriggerLegFor(5.0f, 5.0f) == D::CanopyTriggerLeg::Knock);
    Check("on the trigger knocks",
          D::CanopyTriggerLegFor(0.0f, 5.0f) == D::CanopyTriggerLeg::Knock);
}

}  // namespace

int main()
{
    ASameMapTriggerHopIsReadByPositionNotByMap();
    ARideFromTheCanopyGetsTheTriggerAsItsFirstLeg();
    ACanopyMemberFarFromTheTriggerWalksThereRatherThanSteps();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
