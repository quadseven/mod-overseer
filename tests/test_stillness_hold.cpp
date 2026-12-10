/*
 * The stillness hold register, driven through its port (#1841).
 *
 * Every case here is a rule that spans more than one poll, which is why it
 * could only be checked by grepping src/mod_overseer.cpp until the register
 * was pure: the verb that placed a hold owns it through a re-assert, an
 * expired-but-uncollected hold hands its strategy debt to the next one, a
 * release refuses another verb's hold, the keep-still sweep re-anchors
 * rather than pins on a taxi, a transport or a new map, leaves combat, lava
 * and a purposeful walk alone, and a `hearth` hold refused for moving casts
 * once the character stands.
 *
 * The effects are asserted in order, because the order is behaviour: the
 * strategy changes go before the stop, the stop before the pin, the pin
 * before stand and dismount.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_stillness_hold.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using OverseerDecisions::OwedHearthStep;
using OverseerStillness::HoldOutcome;
using OverseerStillness::HoldTargetReading;
using OverseerStillness::InMemoryHoldPort;
using OverseerStillness::ReleaseOutcome;
using OverseerStillness::StillnessHoldRegister;

namespace
{

int failures = 0;

#define CHECK(cond)                                                                    \
    do                                                                                 \
    {                                                                                  \
        if (!(cond))                                                                   \
        {                                                                              \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

constexpr float SLACK = 1.0f;
constexpr time_t T0 = 1000000;

// A questing bot standing on map 0: new rpg on, follow off, stay off.
HoldTargetReading Quester(float x = 10.f, float y = 20.f)
{
    HoldTargetReading r;
    r.present = true;
    r.hasBotAI = true;
    r.mapId = 0;
    r.x = x;
    r.y = y;
    r.hasNewRpg = true;
    r.hasMount = false;
    return r;
}

bool EffectsAre(InMemoryHoldPort const& port, std::vector<std::string> const& want)
{
    if (port.effects == want)
        return true;
    std::printf("  effects were:");
    for (std::string const& e : port.effects)
        std::printf(" [%s]", e.c_str());
    std::printf("\n");
    return false;
}

void APlacedHoldTakesItsStrategiesInOrderAndReleaseGivesThemBack()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    HoldTargetReading q = Quester();
    q.sitting = true;
    q.mounted = true;
    q.hasMount = true;
    port.characters["Ada"] = q;
    port.walkInSlot["Ada"] = true;

    auto const placed = holds.Hold(port, "Ada", "summon", 45, true, T0);
    CHECK(placed.outcome == HoldOutcome::Placed);
    CHECK(placed.pinned && placed.stoodUp && placed.dismounted);
    CHECK(EffectsAre(port, {"Ada +stay", "Ada -new rpg", "Ada -mount", "Ada stop",
                            "Ada clear-chase-follow", "Ada pin", "Ada stand", "Ada dismount"}));
    CHECK(holds.HeldStill("Ada", T0 + 44));
    CHECK(!holds.HeldStill("Ada", T0 + 45));
    CHECK(holds.HeldBy("Ada", "summon"));

    port.effects.clear();
    auto const released = holds.Release(port, "Ada", "summon");
    CHECK(released.outcome == ReleaseOutcome::Released);
    CHECK(EffectsAre(port, {"Ada -stay", "Ada +new rpg", "Ada +mount"}));
    CHECK(!holds.Find("Ada"));
}

void AHoldThatLetsItEatLeavesStandAndMountAlone()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    HoldTargetReading q = Quester();
    q.sitting = true;
    q.mounted = true;
    q.hasMount = true;
    port.characters["Bea"] = q;

    auto const placed = holds.Hold(port, "Bea", "food", 30, false, T0);
    CHECK(placed.outcome == HoldOutcome::Placed);
    CHECK(!placed.stoodUp && !placed.dismounted);
    CHECK(!holds.Find("Bea")->stoodItUp && !holds.Find("Bea")->dismountedIt);
    CHECK(port.characters["Bea"].sitting && port.characters["Bea"].mounted);
}

void AReassertKeepsThePlacingVerbAndTakesBackWhatWasHandedBack()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    port.characters["Cy"] = Quester();
    holds.Hold(port, "Cy", "stage", 600, true, T0);

    // Something handed `new rpg` back and walked it mid-hold.
    port.characters["Cy"].hasNewRpg = true;
    port.walkInSlot["Cy"] = true;
    holds.LetWalk("Cy", 20, T0 + 5);
    port.effects.clear();
    auto const again = holds.Hold(port, "Cy", "summon", 45, true, T0 + 10);
    CHECK(again.outcome == HoldOutcome::Reasserted);
    CHECK(again.verb == "stage");
    CHECK(again.retaken == 1);
    CHECK(holds.HeldBy("Cy", "stage"));
    CHECK(holds.Find("Cy")->until == T0 + 600);  // the ceiling is not extended
    CHECK(holds.Find("Cy")->walkingUntil == 0);   // a re-assert ends the walk
    CHECK(EffectsAre(port, {"Cy -new rpg", "Cy stop", "Cy clear-chase-follow", "Cy pin"}));
}

void AReassertRecordsTheStrategiesItTookSoTheReleaseGivesThemBack()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    port.characters["Gus"] = Quester();  // follow off when the hold is placed
    holds.Hold(port, "Gus", "stage", 600, true, T0);
    CHECK(!holds.Find("Gus")->removedFollow);

    // Follow is handed back mid-hold and the re-assert takes it off again.
    port.characters["Gus"].hasFollow = true;
    port.effects.clear();
    auto const again = holds.Hold(port, "Gus", "summon", 45, true, T0 + 10);
    CHECK(again.outcome == HoldOutcome::Reasserted);
    CHECK(holds.Find("Gus")->removedFollow);

    // The release repays what the placement took and what the re-assert took.
    port.effects.clear();
    CHECK(holds.Release(port, "Gus", "stage").outcome == ReleaseOutcome::Released);
    CHECK(EffectsAre(port, {"Gus -stay", "Gus +follow", "Gus +new rpg"}));
}

void ExpiredUncollectedDebtIsCarriedToTheNextVerb()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    port.characters["Di"] = Quester();
    port.characters["Di"].sitting = true;
    holds.Hold(port, "Di", "conjure", 45, true, T0);  // took stay, new rpg; stood it up

    // The hold expired and the sweep has not run; the next verb finds stay
    // already on and new rpg already off, so its own plan takes nothing.
    auto const next = holds.Hold(port, "Di", "hearth", 45, true, T0 + 50);
    CHECK(next.outcome == HoldOutcome::Placed);
    CHECK(!next.plan.addStay && !next.plan.dropNewRpg);
    auto const* record = holds.Find("Di");
    CHECK(record && record->verb == "hearth");
    CHECK(record->addedStay && record->removedNewRpg && record->stoodItUp);

    port.effects.clear();
    CHECK(holds.Release(port, "Di", "hearth").outcome == ReleaseOutcome::Released);
    CHECK(EffectsAre(port, {"Di -stay", "Di +new rpg"}));
}

void AReleaseIsFencedToItsOwnVerb()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    port.characters["Ed"] = Quester();
    holds.Hold(port, "Ed", "stage", 600, true, T0);
    port.effects.clear();

    auto const refused = holds.Release(port, "Ed", "mail");
    CHECK(refused.outcome == ReleaseOutcome::WrongVerb);
    CHECK(refused.record.verb == "stage");
    CHECK(port.effects.empty());
    CHECK(holds.HeldBy("Ed", "stage"));

    CHECK(holds.Release(port, "Ed").outcome == ReleaseOutcome::Released);  // unfenced
    CHECK(holds.Release(port, "Ed").outcome == ReleaseOutcome::NotHeld);
}

void AReleaseWithNoBotAIDropsTheRecordAndChangesNothing()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    port.characters["Fi"] = Quester();
    holds.Hold(port, "Fi", "summon", 45, true, T0);
    port.characters.erase("Fi");  // logged out
    port.effects.clear();
    CHECK(holds.Release(port, "Fi", "summon").outcome == ReleaseOutcome::DroppedNoAI);
    CHECK(port.effects.empty());
    CHECK(!holds.Find("Fi"));
}

void ATaxiRefusesAHoldAndKeepsTheOneStanding()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    HoldTargetReading q = Quester();
    q.inFlight = true;
    port.characters["Gus"] = q;
    auto const refused = holds.Hold(port, "Gus", "summon", 45, true, T0);
    CHECK(refused.outcome == HoldOutcome::RefusedInFlight && !refused.alreadyHeld);
    CHECK(port.effects.empty() && holds.Empty());

    port.characters["Gus"].inFlight = false;
    holds.Hold(port, "Gus", "stage", 600, true, T0);
    port.characters["Gus"].inFlight = true;
    port.effects.clear();
    auto const kept = holds.Hold(port, "Gus", "summon", 45, true, T0 + 1);
    CHECK(kept.outcome == HoldOutcome::RefusedInFlight && kept.alreadyHeld);
    CHECK(port.effects.empty() && holds.HeldBy("Gus", "stage"));
}

void TheSweepRetakesADriftedPin()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    port.characters["Hal"] = Quester(10.f, 20.f);
    holds.Hold(port, "Hal", "summon", 45, true, T0);

    port.characters["Hal"].x = 10.5f;  // inside the slack: the pin's own settle
    port.effects.clear();
    CHECK(holds.KeepStill(port, T0 + 1, SLACK).empty());
    CHECK(port.effects.empty());

    port.characters["Hal"].x = 14.f;  // dragged four yards
    port.walkInSlot["Hal"] = true;
    auto const retaken = holds.KeepStill(port, T0 + 2, SLACK);
    CHECK(retaken.size() == 1 && retaken[0].name == "Hal" && retaken[0].verb == "summon");
    CHECK(retaken.size() == 1 && retaken[0].retaken == 1 && retaken[0].driftYards > 3.9f);
    CHECK(EffectsAre(port, {"Hal stop", "Hal clear-chase-follow", "Hal pin"}));
    CHECK(holds.Find("Hal")->anchorX == 14.f);  // re-anchored where it stands

    // Past the deadline the sweep leaves it to the release.
    port.characters["Hal"].x = 30.f;
    port.effects.clear();
    CHECK(holds.KeepStill(port, T0 + 45, SLACK).empty());
    CHECK(port.effects.empty());
}

void TheSweepReanchorsOnATaxiATransportOrANewMap()
{
    for (int exemption = 0; exemption < 3; ++exemption)
    {
        InMemoryHoldPort port;
        StillnessHoldRegister holds;
        port.characters["Ivy"] = Quester(0.f, 0.f);
        holds.Hold(port, "Ivy", "stage", 600, true, T0);
        HoldTargetReading& c = port.characters["Ivy"];
        c.x = 50.f;
        if (exemption == 0)
            c.inFlight = true;
        else if (exemption == 1)
            c.onTransport = true;
        else
            c.mapId = 1;
        port.walkInSlot["Ivy"] = true;
        port.effects.clear();
        CHECK(holds.KeepStill(port, T0 + 1, SLACK).empty());
        CHECK(port.effects.empty());
        CHECK(holds.Find("Ivy")->anchorX == 50.f);
        CHECK(holds.Find("Ivy")->anchorMapId == c.mapId);
    }
}

void TheSweepLeavesCombatLavaAndAPurposefulWalkAlone()
{
    for (int exemption = 0; exemption < 3; ++exemption)
    {
        InMemoryHoldPort port;
        StillnessHoldRegister holds;
        port.characters["Jo"] = Quester(0.f, 0.f);
        holds.Hold(port, "Jo", "summon", 45, true, T0);
        HoldTargetReading& c = port.characters["Jo"];
        c.x = 9.f;
        if (exemption == 0)
            c.inCombat = true;
        else if (exemption == 1)
            c.feetInLethalLiquid = true;
        else
            holds.LetWalk("Jo", 20, T0);  // the summon's last few yards (#357)
        port.walkInSlot["Jo"] = true;
        port.effects.clear();
        CHECK(holds.KeepStill(port, T0 + 1, SLACK).empty());
        CHECK(port.effects.empty());
        CHECK(holds.Find("Jo")->anchorX == 0.f);  // not re-anchored either
    }

    // The walk's window closes, and the sweep pins again.
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    port.characters["Jo"] = Quester(0.f, 0.f);
    holds.Hold(port, "Jo", "summon", 45, true, T0);
    holds.LetWalk("Jo", 20, T0);
    port.characters["Jo"].x = 9.f;
    port.walkInSlot["Jo"] = true;
    CHECK(holds.KeepStill(port, T0 + 20, SLACK).size() == 1);
}

void AnArrivalHoldsHereForItsLinger()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    port.characters["Kit"] = Quester(0.f, 0.f);
    holds.Hold(port, "Kit", "mail", 45, true, T0);
    holds.LetWalk("Kit", 60, T0);
    port.characters["Kit"].x = 30.f;
    port.effects.clear();
    CHECK(holds.HoldHere(port, "Kit", 15, T0 + 30));
    CHECK(EffectsAre(port, {"Kit stop", "Kit pin-nothing"}));
    auto const* record = holds.Find("Kit");
    CHECK(record->walkingUntil == 0 && record->until == T0 + 45 && record->anchorX == 30.f);
    CHECK(!holds.HoldHere(port, "Nobody", 15, T0));
}

void TheCeilingReleasesOnlyWhatNoRowStillOwns()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    port.characters["Lu"] = Quester();
    port.characters["Mo"] = Quester();
    port.characters["Ned"] = Quester();
    holds.Hold(port, "Lu", "summon", 45, true, T0);
    holds.Hold(port, "Mo", "conjure", 45, true, T0);
    holds.Hold(port, "Ned", "stage", 600, true, T0);
    auto const due = holds.DueForRelease(
        T0 + 45, [](std::string const& name) { return name == "Mo"; });
    CHECK(due == std::vector<std::string>{"Lu"});
    CHECK(holds.DueForRelease(T0 + 44, nullptr).empty());
}

void AHearthRefusedForMovingCastsOnceItStands()
{
    InMemoryHoldPort port;
    StillnessHoldRegister holds;
    port.characters["Oz"] = Quester();
    port.characters["Oz"].mapId = 1;
    port.characters["Pat"] = Quester();
    holds.Hold(port, "Oz", "hearth", 45, true, T0);
    holds.Hold(port, "Pat", "summon", 45, true, T0);

    holds.NoteHearth("Pat", "character is moving", 1, T0);  // not a hearth hold
    CHECK(!holds.Find("Pat")->hearthOwed);
    holds.NoteHearth("Oz", "on cooldown", 1, T0);
    CHECK(holds.OwedHearths(T0 + 1).empty());
    CHECK(holds.Find("Oz")->hearthRefusal == "on cooldown");

    holds.NoteHearth("Oz", "character is moving", 1, T0);
    CHECK(holds.OwedHearths(T0 + 1) == std::vector<std::string>{"Oz"});
    CHECK(holds.OwedHearths(T0 + 45).empty());  // past the ceiling, owed nothing

    CHECK(holds.StepOwedHearth(port, "Oz", false, T0 + 5) == OwedHearthStep::Wait);
    port.characters["Oz"].moving = true;
    CHECK(holds.StepOwedHearth(port, "Oz", false, T0 + 20) == OwedHearthStep::Wait);
    port.characters["Oz"].moving = false;
    CHECK(holds.StepOwedHearth(port, "Oz", true, T0 + 20) == OwedHearthStep::None);
    CHECK(holds.StepOwedHearth(port, "Oz", false, T0 + 20) == OwedHearthStep::Cast);
    CHECK(!holds.Find("Oz")->hearthOwed);  // the debt is paid once
    CHECK(holds.StepOwedHearth(port, "Oz", false, T0 + 21) == OwedHearthStep::None);

    holds.NoteHearth("Oz", "character is moving", 1, T0 + 22);
    port.characters["Oz"].mapId = 2;
    CHECK(holds.StepOwedHearth(port, "Oz", false, T0 + 40) == OwedHearthStep::Stale);
}

}  // namespace

int main()
{
    APlacedHoldTakesItsStrategiesInOrderAndReleaseGivesThemBack();
    AHoldThatLetsItEatLeavesStandAndMountAlone();
    AReassertKeepsThePlacingVerbAndTakesBackWhatWasHandedBack();
    AReassertRecordsTheStrategiesItTookSoTheReleaseGivesThemBack();
    ExpiredUncollectedDebtIsCarriedToTheNextVerb();
    AReleaseIsFencedToItsOwnVerb();
    AReleaseWithNoBotAIDropsTheRecordAndChangesNothing();
    ATaxiRefusesAHoldAndKeepsTheOneStanding();
    TheSweepRetakesADriftedPin();
    TheSweepReanchorsOnATaxiATransportOrANewMap();
    TheSweepLeavesCombatLavaAndAPurposefulWalkAlone();
    AnArrivalHoldsHereForItsLinger();
    TheCeilingReleasesOnlyWhatNoRowStillOwns();
    AHearthRefusedForMovingCastsOnceItStands();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("the stillness hold register holds, hands over and lets go through its port\n");
    return EXIT_SUCCESS;
}
