/*
 * The sweep's copy guard decides on the slot the piece will go into, in both
 * trinket slots (wow-overseer#2358, reopened).
 *
 * Reads src/mod_overseer.cpp as text, because the wiring lives in the adapter,
 * which this binary cannot compile. The rule is pinned by
 * tests/test_gear_trinket_second_slot.cpp. This pins that the guard is not
 * gated on the core naming trinket slot 1 (the gap that let a second copy back
 * on), that it asks the shared rule about the resolved target, and that it runs
 * before the candidate is compared against anything.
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

// Whitespace and line breaks do not matter to the call, so the pin ignores them.
std::string Squash(std::string const& text)
{
    std::string out;
    for (char c : text)
        if (c != ' ' && c != '\n' && c != '\t')
            out += c;
    return out;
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

    std::string const sweep = Body(
        src, "    void SweepGear(Player* bot, OverseerDecisions::GearWearer const& who)",
        "\n    }\n\n");
    Check("SweepGear found", !sweep.empty());

    Check("the guard is no longer gated on the core naming trinket slot 1",
          !Has(sweep, "if (found == EQUIPMENT_SLOT_TRINKET1)"));
    Check("the guard runs for the resolved target in either trinket slot",
          Has(sweep, "if (target == EQUIPMENT_SLOT_TRINKET1 || target == EQUIPMENT_SLOT_TRINKET2)"));
    Check("it asks the shared rule about the target, with both worn trinkets",
          Squash(sweep).find(
              Squash("OverseerDecisions::GearIsSecondCopyInSlot(true, item->GetEntry(), "
                     "GearWornEntry(bot, EQUIPMENT_SLOT_TRINKET1), "
                     "GearWornEntry(bot, EQUIPMENT_SLOT_TRINKET2), "
                     "target == EQUIPMENT_SLOT_TRINKET1)")) != std::string::npos);

    // Order: the resolved target is known only after the ring-or-trinket
    // choice, and the copy is refused before the candidate is compared.
    std::size_t const choice = sweep.find("else if (found == EQUIPMENT_SLOT_FINGER1 || found == EQUIPMENT_SLOT_TRINKET1)");
    std::size_t const guard = sweep.find("if (target == EQUIPMENT_SLOT_TRINKET1 || target == EQUIPMENT_SLOT_TRINKET2)");
    std::size_t const compare = sweep.find("OverseerDecisions::GearCompare(candidate, incumbent)");
    Check("the guard comes after the ring-or-trinket choice of target",
          choice != std::string::npos && guard != std::string::npos && choice < guard);
    Check("and before the candidate is compared",
          guard != std::string::npos && compare != std::string::npos && guard < compare);

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok - a trinket worn twice is refused in either trinket slot\n");
    return 0;
}
