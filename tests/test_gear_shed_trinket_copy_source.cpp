/*
 * A trinket already worn in both slots comes off once (wow-overseer#2358).
 *
 * Reads src/mod_overseer.cpp as text: the wiring lives in the adapter, which
 * this binary cannot compile. Which pair is a copy is decided by
 * OverseerDecisions::GearIsSecondCopyOfTrinket, pinned in
 * tests/test_gear_converges.cpp; this pins that the gear sweep asks it about
 * what is WORN, takes the second slot's copy off into the bags before it
 * looks at anything carried, and checks the world rather than trusting the
 * swap.
 */

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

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

std::string Body(std::string const& src, char const* signature, char const* close)
{
    std::size_t const at = src.find(signature);
    if (at == std::string::npos)
        return std::string();
    std::size_t const end = src.find(close, at);
    return src.substr(at, end == std::string::npos ? std::string::npos : end - at);
}

bool Has(std::string const& hay, char const* needle)
{
    return hay.find(needle) != std::string::npos;
}

} // namespace

int main()
{
    std::ifstream in("src/mod_overseer.cpp");
    if (!in)
    {
        std::printf("FAIL could not read src/mod_overseer.cpp (run from the repo root)\n");
        return 1;
    }
    std::stringstream buf;
    buf << in.rdbuf();
    std::string const src = buf.str();

    std::string const shed = Body(
        src, "    bool ShedSecondTrinketCopy(Player* bot, OverseerDecisions::GearWearer const& who)",
        "\n    }\n\n");
    Check("ShedSecondTrinketCopy found", !shed.empty());
    Check("it reads both worn trinket slots",
          Has(shed, "GearWornEntry(bot, EQUIPMENT_SLOT_TRINKET1)") &&
              Has(shed, "GearWornEntry(bot, EQUIPMENT_SLOT_TRINKET2)"));
    Check("it asks the shared rule whether the second slot holds a copy of the first",
          Has(shed, "OverseerDecisions::GearIsSecondCopyOfTrinket(true, second, first)"));
    Check("it takes the copy off into the bags only when the bags have room",
          Has(shed, "bot->CanStoreItem(NULL_BAG, NULL_SLOT, dest, copy, false) != EQUIP_ERR_OK") &&
              Has(shed, "bot->SwapItem(copy->GetPos(), dest.front().pos);"));
    Check("it asks the world whether the copy came off rather than trusting the swap",
          Has(shed, "if (GearWornEntry(bot, EQUIPMENT_SLOT_TRINKET2) == second)"));

    std::string const sweep = Body(
        src, "    void SweepGear(Player* bot, OverseerDecisions::GearWearer const& who)",
        "\n    }\n\n");
    Check("SweepGear found", !sweep.empty());
    std::size_t const alive = sweep.find("if (!bot->IsAlive() || bot->IsInCombat())");
    std::size_t const call = sweep.find("if (ShedSecondTrinketCopy(bot, who))\n            return;");
    std::size_t const loop = sweep.find("for (Item* item : GearCarried(bot))");
    Check("the sweep sheds a worn copy", call != std::string::npos);
    Check("only alive and out of combat",
          alive != std::string::npos && call != std::string::npos && alive < call);
    Check("and before it weighs anything carried, so a copy never meets the slot",
          call != std::string::npos && loop != std::string::npos && call < loop);

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok - a trinket worn twice comes off once\n");
    return 0;
}
