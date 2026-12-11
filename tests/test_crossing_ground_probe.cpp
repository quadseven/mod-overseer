/*
 * Rut'theran Village, map 1: the Moonspray's stop has no surveyed berth
 * (#1481). Every walk into its mooring node ends in the water, no creature
 * spawns within 60 yards of the mooring, and the only gameobject on the pier
 * is a seasonal banner. The navmesh holds the pier, and a ground probe reads
 * it: (8545.2, 1017.0, 6.09), 10.9 yards from the mooring and 0.02 from the
 * 6.07 deck, inside both `PickBerth` limits.
 *
 * `BerthFromGroundProbe` admits a navmesh-probed ground point as pier evidence
 * when it is finite, within the berth reach of the mooring, and level with a
 * deck. It goes through the same reach and deck-step test `PickBerth` already
 * applies to surveyed points and pier spawns, so nothing new is invented.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cmath>
#include <cstdio>
#include <vector>

using OverseerDecisions::BerthCandidate;
using OverseerDecisions::BerthFromGroundProbe;
using OverseerDecisions::BerthLimits;
using OverseerDecisions::LevelBerths;
using OverseerDecisions::PierSpawn;

namespace
{

int failures = 0;

void CheckBool(char const* what, bool got, bool want)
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

BerthLimits Berth()
{
    BerthLimits l;
    l.reachYards = 40.f;
    l.deckStepYards = 3.f;
    return l;
}

// The Moonspray's mooring on map 1, and the deck level its crew stands at.
// The probed pier ground is 10.9 yards from the mooring and 0.02 from 6.07.
float const MOORING_X = 8545.2f;
float const MOORING_Y = 1006.1f;
std::vector<float> const MOONSPRAY_DECKS = {6.07f, 11.4f};

// The navmesh-probed pier ground: finite, in reach, level with the deck.
BerthCandidate const PIER_PROBE = {8545.2f, 1017.0f, 6.09f};

// The water line under the pier: level with no deck.
BerthCandidate const WATER_POINT = {8545.2f, 1017.0f, 0.f};

// A dune point 117.8 yards from the mooring: outside reach.
BerthCandidate const DUNE_POINT = {8545.2f, 1123.9f, 6.09f};

// Non-finite: not ground at all.
BerthCandidate const NOT_A_POINT = {NAN, 1017.0f, 6.09f};

void TheProbedPierGroundIsAdmitted()
{
    CheckBool("the plank head against the Moonspray's deck levels",
              BerthFromGroundProbe(PIER_PROBE.x, PIER_PROBE.y, PIER_PROBE.z,
                                   MOORING_X, MOORING_Y, MOONSPRAY_DECKS, Berth()),
              true);
}

void AWaterLevelPointIsNoBerth()
{
    CheckBool("a water-level point is not level with the deck",
              BerthFromGroundProbe(WATER_POINT.x, WATER_POINT.y, WATER_POINT.z,
                                   MOORING_X, MOORING_Y, MOONSPRAY_DECKS, Berth()),
              false);
}

void OutOfReachIsRefused()
{
    CheckBool("the dune point 117.8 yards out is beyond reach",
              BerthFromGroundProbe(DUNE_POINT.x, DUNE_POINT.y, DUNE_POINT.z,
                                   MOORING_X, MOORING_Y, MOONSPRAY_DECKS, Berth()),
              false);
}

void NonFiniteIsRefused()
{
    CheckBool("a non-finite point is not ground",
              BerthFromGroundProbe(NOT_A_POINT.x, NOT_A_POINT.y, NOT_A_POINT.z,
                                   MOORING_X, MOORING_Y, MOONSPRAY_DECKS, Berth()),
              false);
}

void ZeroLimitsAdmitNothing()
{
    BerthLimits none;
    none.reachYards = 0.f;
    none.deckStepYards = 0.f;
    CheckBool("zero reach admits nothing",
              BerthFromGroundProbe(PIER_PROBE.x, PIER_PROBE.y, PIER_PROBE.z,
                                   MOORING_X, MOORING_Y, MOONSPRAY_DECKS, none),
              false);
    none.reachYards = 40.f;
    none.deckStepYards = 0.f;
    CheckBool("zero deck step admits nothing",
              BerthFromGroundProbe(PIER_PROBE.x, PIER_PROBE.y, PIER_PROBE.z,
                                   MOORING_X, MOORING_Y, MOONSPRAY_DECKS, none),
              false);
}

// Mirror the adapter sequence: the existing LevelBerths inputs can be empty,
// then the ground-probe predicate admits a point that the adapter appends to
// this stop's berth list. The source test pins that wiring.
void ProbeFillsLevelBerthsWhenNothingElseDid()
{
    std::vector<BerthCandidate> const dry{};          // no surveyed berth
    std::vector<PierSpawn> const none{};              // no pier spawns either
    std::vector<BerthCandidate> got = LevelBerths(
        dry, none, MOORING_X, MOORING_Y, MOONSPRAY_DECKS, Berth());
    CheckInt("no surveyed or spawned berth", static_cast<long>(got.size()), 0);
    if (BerthFromGroundProbe(PIER_PROBE.x, PIER_PROBE.y, PIER_PROBE.z,
                             MOORING_X, MOORING_Y, MOONSPRAY_DECKS, Berth()))
        got.push_back(PIER_PROBE);
    CheckInt("an admitted ground probe fills the berth list", static_cast<long>(got.size()), 1);
    if (!got.empty())
        CheckBool("the admitted pier coordinates are retained",
                  got.front().x == PIER_PROBE.x && got.front().y == PIER_PROBE.y &&
                      got.front().z == PIER_PROBE.z,
                  true);
}

}  // namespace

int main()
{
    TheProbedPierGroundIsAdmitted();
    AWaterLevelPointIsNoBerth();
    OutOfReachIsRefused();
    NonFiniteIsRefused();
    ZeroLimitsAdmitNothing();
    ProbeFillsLevelBerthsWhenNothingElseDid();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("PASS: BerthFromGroundProbe admits the probed pier and refuses "
                "water, out-of-reach, non-finite and zero-limit points\n");
    return 0;
}
