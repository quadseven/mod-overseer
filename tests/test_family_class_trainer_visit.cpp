/*
 * A family member's own visit to its class trainer (wow-overseer#4483).
 *
 * The family's training stop walks the leader, so a member far from him never
 * came to a trainer, and a member that walked to one on an errand of its own
 * bought nothing there. The rule says which arrival buys; the second half
 * holds the adapter to asking it, on the member's own gold.
 */

#include "overseer_decisions.h"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int failures = 0;

void Check(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::cerr << "FAIL " << what << "\n";
    ++failures;
}

std::string Between(std::string const& text, char const* from, char const* to)
{
    std::size_t const start = text.find(from);
    std::size_t const end = start == std::string::npos ? start : text.find(to, start);
    if (end == std::string::npos)
    {
        std::cerr << "FAIL cannot find '" << from << "' to '" << to << "'\n";
        ++failures;
        return "";
    }
    return text.substr(start, end - start);
}

void Holds(std::string const& text, char const* needle, char const* what)
{
    Check(what, text.find(needle) != std::string::npos, true);
}
}  // namespace

int main()
{
    using OverseerDecisions::ArrivalBuysClassSpells;

    Check("a member sent to its class trainer buys there",
          ArrivalBuysClassSpells("class trainer", false), true);
    Check("a talent reset keeps the purse for itself",
          ArrivalBuysClassSpells("class trainer", true), false);
    // Every other aim keeps its meaning: nothing is bought in passing.
    for (char const* aim : {"", "trainer", "profession trainer", "vendor", "banker",
                            "trainer:4773", "4773", "at:1:-10,20,30"})
        Check(aim, ArrivalBuysClassSpells(aim, false), false);

    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
    {
        std::cerr << "cannot read src/mod_overseer.cpp\n";
        return EXIT_FAILURE;
    }
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    std::string const arrival =
        Between(text, "TrainFishingOnArrival(name, bot, entry);",
                "_travelAims.Release(name, \"the travel drive (arrived)\");");
    Holds(arrival, "OverseerDecisions::ArrivalBuysClassSpells(", "the arrival asks the rule");
    Holds(arrival, "_respecErrands.count(name) != 0", "a pending talent reset is told to it");
    Holds(arrival, "BuyClassSpellsOnArrival(name, bot, entry);",
          "the purchase is made before the errand is released");

    std::string const visit = Between(text, "void BuyClassSpellsOnArrival(", "\n    }\n");
    Holds(visit, "IsTrainerValidForPlayer(bot)", "only a trainer of the member's class");
    Holds(visit, "BuyAffordableClassSpells(trainer, npc, bot", "the shared purchase is used");

    if (failures)
        return EXIT_FAILURE;
    std::cout << "ok: a family member's own visit to its class trainer buys its spells\n";
    return EXIT_SUCCESS;
}
