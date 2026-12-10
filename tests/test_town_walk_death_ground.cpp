/*
 * A town counter whose walk crosses ground the family burned on is not chosen
 * (wow-overseer#2536).
 *
 * THE FIXTURE IS THE DEV REALM'S OWN, read from overseer_death on 2026-11-29:
 * the lava band inside Blackrock Mountain (map 0, zone 46) where a leader
 * walking to the nearest vendor died again and again, and the vendor it was
 * sent to (entry 14437 at -7648.8, -630.9). The leader set off from the
 * mountain's south face near (-7595, -1215). The bridge already refuses such
 * a walk at its own door; the raid run's bag walk and the dungeon run's TOWN
 * step write the keyword themselves, so the module has to ask the same
 * question when it picks the holder.
 *
 * Compiled without AzerothCore, like every other test here.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

using OverseerDecisions::ChooseTravelTarget;
using OverseerDecisions::DeathsAlongWalk;
using OverseerDecisions::LiquidDeathSpot;
using OverseerDecisions::TOWN_WALK_DEATH_LIMITS;
using OverseerDecisions::TravelTargetCandidate;
using OverseerDecisions::TravelTargetVerdict;
using OverseerDecisions::WalkCrossesDeathGround;

namespace
{

int failures = 0;

void Check(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, wanted %s\n", what, got ? "true" : "false",
                want ? "true" : "false");
    ++failures;
}

void CheckInt(char const* what, long got, long want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %ld, wanted %ld\n", what, got, want);
    ++failures;
}

// Self deaths in magma, zone 46, 2026-11-22 to 2026-11-29 (positions rounded).
std::vector<LiquidDeathSpot> BlackrockLava()
{
    return {
        {0, -7569.7f, -800.1f}, {0, -7593.6f, -834.3f}, {0, -7573.1f, -804.7f},
        {0, -7601.4f, -837.1f}, {0, -7589.0f, -824.7f}, {0, -7628.5f, -861.3f},
        {0, -7575.5f, -808.1f}, {0, -7603.1f, -864.4f}, {0, -7598.3f, -828.1f},
        {0, -7593.0f, -830.3f}, {0, -7622.5f, -862.8f}, {0, -7579.9f, -815.1f},
        {0, -7567.3f, -796.6f}, {0, -7570.6f, -801.0f}, {0, -7604.0f, -838.5f},
    };
}

constexpr float START_X = -7595.f;
constexpr float START_Y = -1215.f;
constexpr float VENDOR_X = -7648.8f;
constexpr float VENDOR_Y = -630.9f;

void TheLavaRoadIsRefused()
{
    auto const deaths = BlackrockLava();
    Check("the walk to the Blackrock vendor crosses the lava band",
          WalkCrossesDeathGround(deaths, 0, START_X, START_Y, VENDOR_X, VENDOR_Y,
                                 TOWN_WALK_DEATH_LIMITS),
          true);
    Check("counted deaths reach the floor",
          DeathsAlongWalk(deaths, 0, START_X, START_Y, VENDOR_X, VENDOR_Y,
                          TOWN_WALK_DEATH_LIMITS) >= TOWN_WALK_DEATH_LIMITS.minDeaths,
          true);
}

void AClearWalkIsNot()
{
    auto const deaths = BlackrockLava();
    // Due east along the south face, a thousand yards clear of the band.
    Check("a walk that never comes near the band is clear",
          WalkCrossesDeathGround(deaths, 0, START_X, START_Y, -7000.f, -1300.f,
                                 TOWN_WALK_DEATH_LIMITS),
          false);
    // The same line on another map reads none of these deaths.
    Check("deaths on another map do not count",
          WalkCrossesDeathGround(deaths, 1, START_X, START_Y, VENDOR_X, VENDOR_Y,
                                 TOWN_WALK_DEATH_LIMITS),
          false);
    Check("no deaths, no refusal",
          WalkCrossesDeathGround({}, 0, START_X, START_Y, VENDOR_X, VENDOR_Y,
                                 TOWN_WALK_DEATH_LIMITS),
          false);
}

void FewDeathsAreAnAccident()
{
    std::vector<LiquidDeathSpot> two = {{0, -7600.f, -830.f}, {0, -7610.f, -840.f}};
    Check("two deaths on the way are below the floor",
          WalkCrossesDeathGround(two, 0, START_X, START_Y, VENDOR_X, VENDOR_Y,
                                 TOWN_WALK_DEATH_LIMITS),
          false);
}

void DeathsBesideTheWalkerDoNotPinIt()
{
    // A walker standing in the band: the deaths around its own feet are where
    // it already is, not ground the walk crosses, so a walk leading straight
    // out the far side of the band is not refused on them.
    std::vector<LiquidDeathSpot> here = {
        {0, -7600.f, -830.f}, {0, -7605.f, -835.f}, {0, -7595.f, -825.f},
        {0, -7610.f, -832.f},
    };
    Check("deaths at the walker's own feet do not refuse the walk out",
          WalkCrossesDeathGround(here, 0, -7600.f, -830.f, -7600.f, -1300.f,
                                 TOWN_WALK_DEATH_LIMITS),
          false);
    CheckInt("none of them is counted",
             long(DeathsAlongWalk(here, 0, -7600.f, -830.f, -7600.f, -1300.f,
                                  TOWN_WALK_DEATH_LIMITS)),
             0);
}

void ADeathPastTheEndIsNotOnTheWay()
{
    // Deaths beyond the vendor, on the line's extension, are not on the walk.
    std::vector<LiquidDeathSpot> beyond = {
        {0, -7660.f, -500.f}, {0, -7662.f, -495.f}, {0, -7658.f, -505.f},
    };
    Check("deaths past the far end of the walk do not count",
          WalkCrossesDeathGround(beyond, 0, START_X, START_Y, VENDOR_X, VENDOR_Y,
                                 TOWN_WALK_DEATH_LIMITS),
          false);
}

void TheChoiceSkipsTheLethalHolder()
{
    // What the resolver does with the answer: the candidate's route is marked
    // unsurvivable, so the next holder is chosen, or none at all.
    std::vector<TravelTargetCandidate> candidates(2);
    candidates[0].entry = 14437;
    candidates[0].distance = 590.f;
    candidates[0].mayInteract = true;
    candidates[0].routeSurvivable =
        !WalkCrossesDeathGround(BlackrockLava(), 0, START_X, START_Y, VENDOR_X, VENDOR_Y,
                                TOWN_WALK_DEATH_LIMITS);
    candidates[1].entry = 99999;
    candidates[1].distance = 900.f;
    candidates[1].mayInteract = true;
    auto const choice = ChooseTravelTarget(candidates);
    Check("a farther clear holder is chosen", choice.verdict == TravelTargetVerdict::Chosen,
          true);
    CheckInt("the chosen holder is the clear one", choice.index, 1);

    candidates.pop_back();
    auto const none = ChooseTravelTarget(candidates);
    Check("with no clear holder the walk is refused, not taken",
          none.verdict == TravelTargetVerdict::EveryRouteIsLethal, true);
}

}  // namespace

int main()
{
    TheLavaRoadIsRefused();
    AClearWalkIsNot();
    FewDeathsAreAnAccident();
    DeathsBesideTheWalkerDoNotPinIt();
    ADeathPastTheEndIsNotOnTheWay();
    TheChoiceSkipsTheLethalHolder();
    if (failures)
    {
        std::printf("town walk death ground: %d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("town walk death ground: all checks passed\n");
    return EXIT_SUCCESS;
}
