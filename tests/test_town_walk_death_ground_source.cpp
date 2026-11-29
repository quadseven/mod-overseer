/*
 * Source contract for the town counter death-ground gate (wow-overseer#2536).
 *
 * The rule is proved in test_town_walk_death_ground.cpp. What only the adapter
 * can get wrong is whether the travel resolver asks it: the raid run's bag
 * walk and the dungeon run's TOWN step claim a `vendor` keyword themselves,
 * and the holder is picked in ResolveTravelTargetOnMap. A gate that is not
 * called there leaves those walks exactly as they were, into the lava.
 */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int Fail(char const* what)
{
    std::cerr << what << "\n";
    return EXIT_FAILURE;
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    std::size_t const resolver = text.find("bool ResolveTravelTargetOnMap(");
    if (resolver == std::string::npos)
        return Fail("cannot find ResolveTravelTargetOnMap");
    std::size_t const choose = text.find("OverseerDecisions::ChooseTravelTarget(candidates)", resolver);
    if (choose == std::string::npos)
        return Fail("cannot find the resolver's choice");
    std::string const body = text.substr(resolver, choose - resolver);

    std::size_t const gate = body.find("OverseerDecisions::WalkCrossesDeathGround(");
    if (gate == std::string::npos)
        return Fail("the resolver must ask WalkCrossesDeathGround before it chooses");
    std::size_t const scope = body.rfind("if (townCounterRole)", gate);
    if (scope == std::string::npos || gate - scope > 1500)
        return Fail("the death-ground gate is for town counter roles");
    if (body.find("routeSurvivable = false", gate) == std::string::npos)
        return Fail("a crossing must mark the candidate's route unsurvivable");
    if (body.find("LiquidDeathSpots(") == std::string::npos)
        return Fail("the resolver must read the liquid death ledger");

    std::size_t const reader = text.find("LiquidDeathSpots(");
    std::size_t const sql = text.find("liquid_type IN ('magma', 'slime')");
    if (reader == std::string::npos || sql == std::string::npos)
        return Fail("the ledger must read self deaths in magma or slime from overseer_death");
    if (text.find("LIQUID_DEATH_READ_SECONDS") == std::string::npos)
        return Fail("the ledger must be read on its own clock, not once per resolve");

    std::cout << "town walk death ground source: all checks passed\n";
    return EXIT_SUCCESS;
}
