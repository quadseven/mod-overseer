/*
 * A TRINKET IS WORN ONCE, IN EITHER TRINKET SLOT (wow-overseer#2358, reopened).
 *
 * The sweep's copy guard used to run only when the core named trinket slot 1
 * for a carried piece. With slot 1 occupied the core names slot 2, the guard was
 * skipped, and the second copy went back on right after the shed: the repeat
 * equip cycle measured on the dev realm on 2026-12-07. The rule itself is one
 * pure function, pinned here for a copy landing in either trinket slot, with
 * the legitimate uses kept as controls: two different trinkets, a pair of the
 * same ring, an empty other slot, and nothing at all.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>

namespace
{

int failures = 0;

void Expect(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL: %s\n", what);
    ++failures;
}

constexpr unsigned HEART = 17744;
constexpr unsigned OTHER = 11302;

// The reproduction: slot 1 wears the Heart, slot 2 is empty, and a copy is
// carried. The core names slot 2, which is the case the old guard skipped.
void ACopyIsRefusedWhenItWouldLandInTheSecondSlot()
{
    Expect("a copy into the empty second slot is refused while the first holds it",
           OverseerDecisions::GearIsSecondCopyInSlot(true, HEART, HEART, 0, false));
}

// The mirror: slot 2 wears the Heart and a copy would land in slot 1.
void ACopyIsRefusedWhenItWouldLandInTheFirstSlot()
{
    Expect("a copy into the first slot is refused while the second holds it",
           OverseerDecisions::GearIsSecondCopyInSlot(true, HEART, 0, HEART, true));
    Expect("a copy into the first slot is refused when both hold it",
           OverseerDecisions::GearIsSecondCopyInSlot(true, HEART, HEART, HEART, true));
    Expect("a copy into the second slot is refused when both hold it",
           OverseerDecisions::GearIsSecondCopyInSlot(true, HEART, HEART, HEART, false));
}

// Control: two different trinkets are the legitimate two-trinket use.
void TwoDifferentTrinketsAreLegitimate()
{
    Expect("a different trinket into the second slot is not a copy",
           !OverseerDecisions::GearIsSecondCopyInSlot(true, OTHER, HEART, 0, false));
    Expect("a different trinket into the first slot is not a copy",
           !OverseerDecisions::GearIsSecondCopyInSlot(true, OTHER, 0, HEART, true));
    Expect("a different trinket into the second slot beside a different first",
           !OverseerDecisions::GearIsSecondCopyInSlot(true, HEART, OTHER, OTHER, false));
}

// Control: an empty other slot, a ring, and an empty entry are never copies.
void AnEmptyOtherSlotARingOrNothingIsNotACopy()
{
    Expect("the first trinket into an empty pair is not a copy",
           !OverseerDecisions::GearIsSecondCopyInSlot(true, HEART, 0, 0, true));
    Expect("the first trinket into an empty second slot is not a copy",
           !OverseerDecisions::GearIsSecondCopyInSlot(true, HEART, 0, 0, false));
    Expect("a pair of the same ring is legitimate, into either finger",
           !OverseerDecisions::GearIsSecondCopyInSlot(false, HEART, HEART, 0, false) &&
               !OverseerDecisions::GearIsSecondCopyInSlot(false, HEART, 0, HEART, true));
    Expect("an empty entry is never a copy",
           !OverseerDecisions::GearIsSecondCopyInSlot(true, 0, 0, 0, false));
}

} // namespace

int main()
{
    ACopyIsRefusedWhenItWouldLandInTheSecondSlot();
    ACopyIsRefusedWhenItWouldLandInTheFirstSlot();
    TwoDifferentTrinketsAreLegitimate();
    AnEmptyOtherSlotARingOrNothingIsNotACopy();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("a trinket worn twice is refused in either slot, and legitimate uses pass\n");
    return EXIT_SUCCESS;
}
