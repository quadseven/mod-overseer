/*
 * A member whose roster row names no talent tree is dressed by the tree its
 * own points stand in.
 *
 * overseer_roster.spec_tab is 255, "no tree chosen", for a family enrolled
 * without one. A warrior, a paladin, a priest, a shaman and a druid then had
 * no gear role: every comparison of theirs came out "cannot be settled", the
 * better piece stayed in the bags and was never put on.
 *
 * The first half is the decision, compiled. The second reads
 * src/mod_overseer.cpp as text: the wiring lives in the adapter, which this
 * binary cannot compile.
 */

#include "overseer_decisions.h"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using OverseerDecisions::GearTreeFor;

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
    uint32_t const none[3] = {0, 0, 0};
    uint32_t const arms[3] = {31, 20, 0};
    uint32_t const protection[3] = {8, 5, 38};

    Check("no tree chosen: the tree the points stand in", GearTreeFor(255, arms) == 0);
    Check("no tree chosen: another tree", GearTreeFor(255, protection) == 2);
    Check("no tree chosen and no point spent: still none", GearTreeFor(255, none) == 255);
    Check("a chosen tree wins over the points", GearTreeFor(2, arms) == 2);
    Check("tree 0 is a choice, not a blank", GearTreeFor(0, protection) == 0);
    // There are three trees, 0 to 2. A tab past them is no choice, so the points
    // decide, and each set of points has its own answer.
    Check("a tab past the last tree is no choice: the points decide", GearTreeFor(3, protection) == 2);
    Check("a tab past the last tree with other points", GearTreeFor(3, arms) == 0);
    Check("a tab past the last tree and no point spent: none", GearTreeFor(3, none) == 255);

    std::ifstream in("src/mod_overseer.cpp");
    if (!in)
    {
        std::printf("FAIL could not read src/mod_overseer.cpp (run from the repo root)\n");
        return 1;
    }
    std::stringstream buf;
    buf << in.rdbuf();
    std::string const src = buf.str();

    std::string const wearer = Body(
        src, "    static OverseerDecisions::GearWearer GearWearerFor(Player* bot, uint8 specTab)",
        "\n    }\n");
    Check("the gear wearer reads the member's own points", Has(wearer, "TalentPointsByTree(bot, points)"));
    Check("the gear role is asked of that tree",
          Has(wearer, "GearRoleFor(bot->getClass(), OverseerDecisions::GearTreeFor(specTab, points))"));

    // FOR GEAR ALONE. The same column spends free talent points and starts a
    // paid reset, and neither may follow from the points already spent.
    std::string const train = Body(src, "    void TrainRoster()", "\n    }\n");
    Check("the talent spend is found", !train.empty());
    Check("the talent spend still asks the roster alone", !Has(train, "GearTreeFor"));
    std::size_t calls = 0;
    for (std::size_t at = src.find("GearTreeFor("); at != std::string::npos;
         at = src.find("GearTreeFor(", at + 1))
        ++calls;
    Check("one caller, the gear wearer", calls == 1);

    if (failures)
        return 1;
    std::printf("ok\n");
    return 0;
}
