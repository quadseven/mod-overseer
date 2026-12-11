/*
 * A decided master-loot drop whose corpse is out of reach for a moment
 * (mod-overseer issue 1806). The handoff used to reach the corpse only through
 * the raid member that killed it, and wrote the drop off as failed the first
 * time that one member was between maps, out of the world or out of the
 * group, even when the decision had come seconds earlier and the corpse and
 * its loot were still there.
 *
 * The rule is pinned here: the drop waits for its corpse until the corpse is
 * surely gone. The wiring is pinned in the source, since Group, Creature and
 * the master-loot give cannot be linked by this harness: the corpse is reached
 * through the anchor, then the recipient and the rest of the ranking, the
 * drop waits while the rule says so, and only then is it marked failed. The
 * ordinary handoff and its full-bag fallback down the ranking are unchanged.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>

using namespace OverseerDecisions;

namespace
{

int failures = 0;

void Expect(bool condition, char const* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

std::string Read(char const* path)
{
    std::ifstream source(path);
    std::ostringstream contents;
    contents << source.rdbuf();
    return contents.str();
}

bool InOrder(std::string const& text, std::initializer_list<char const*> needles)
{
    std::size_t at = 0;
    for (char const* needle : needles)
    {
        at = text.find(needle, at);
        if (at == std::string::npos)
            return false;
        ++at;
    }
    return true;
}

std::string Between(std::string const& text, char const* from, char const* to)
{
    std::size_t const start = text.find(from);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find(to, start);
    if (end == std::string::npos)
        return std::string();
    return text.substr(start, end - start);
}

void TestRule()
{
    // The three drops in the issue were decided 2, 8 and 21 seconds after
    // their rows opened and were written off on the next poll. None of those
    // is a lost corpse.
    Expect(!LootCouncilCorpseLost(2), "a corpse out of reach 2 s after opening is not lost");
    Expect(!LootCouncilCorpseLost(8), "a corpse out of reach 8 s after opening is not lost");
    Expect(!LootCouncilCorpseLost(21), "a corpse out of reach 21 s after opening is not lost");
    Expect(!LootCouncilCorpseLost(LOOT_COUNCIL_MASTER_WAIT_SECONDS + 1),
           "a drop the heuristic just decided still waits for its corpse");
    Expect(!LootCouncilCorpseLost(LOOT_COUNCIL_CORPSE_REACH_SECONDS - 1),
           "the drop waits for the whole reach window");
    Expect(LootCouncilCorpseLost(LOOT_COUNCIL_CORPSE_REACH_SECONDS),
           "a corpse nobody reached for the whole window is lost");
    Expect(LootCouncilCorpseLost(LOOT_COUNCIL_CORPSE_REACH_SECONDS * 10),
           "a long-gone corpse stays lost, so no drop waits forever");
    Expect(LOOT_COUNCIL_CORPSE_REACH_SECONDS > LOOT_COUNCIL_MASTER_WAIT_SECONDS,
           "the reach window outlasts the council's own wait");
}

void TestWiring()
{
    std::string const source = Read("src/mod_overseer.cpp");
    Expect(!source.empty(), "src/mod_overseer.cpp is readable");

    std::string const reach = Between(source, "    Creature* ReachCouncilCorpse(",
                                      "    void GiveCouncilDrops(time_t now)");
    Expect(!reach.empty(), "ReachCouncilCorpse sits just before GiveCouncilDrops(time_t now)");
    Expect(InOrder(reach, {"ObjectAccessor::FindPlayer(drop.anchor)", "drop.recipient",
                           "drop.ranked", "ObjectAccessor::GetCreature(*reacher, drop.creature)",
                           "group = reacher->GetGroup()"}),
           "the corpse is reached through the anchor, then the recipient and the ranking");
    Expect(reach.find("reacher->IsInWorld()") != std::string::npos,
           "a member out of the world is skipped, not used to look the corpse up");

    std::string const give =
        Between(source, "    void GiveCouncilDrops(time_t now)", "    void DriveLootCouncil()");
    Expect(!give.empty(), "GiveCouncilDrops(time_t now) sits just before DriveLootCouncil");
    Expect(give.find("ObjectAccessor::FindPlayer(drop.anchor)") == std::string::npos,
           "the handoff no longer reaches the corpse through the anchor alone");
    Expect(InOrder(give, {"ReachCouncilCorpse(drop, group)",
                          "OverseerDecisions::LootCouncilCorpseLost(", "corpseAwaySaid",
                          "++it;", "continue;",
                          "the corpse was gone before the master looter handed it over"}),
           "an unreached corpse waits while the rule says so, and only then is marked failed");
    // The ordinary handoff and the fallback down the ranking (a recipient
    // whose bags are full is refused, and the next name is tried) still run.
    Expect(InOrder(give, {"GetMasterLooterGuid()", "IsAtLootRewardDistance(creature)",
                          "OverseerLootCouncil::HandOverDrop(", "drop.recipient", "drop.ranked",
                          "MasterLootGive(group, creature, drop.slot, target, why)",
                          "status = 'given'"}),
           "the ordinary handoff and its ranked fallback run through the shared helper");

    std::string const drive = Between(source, "    void DriveLootCouncil()",
                                      "for (CouncilRollWon const& roll : won)");
    Expect(drive.find("GiveCouncilDrops(now);") != std::string::npos,
           "the council's poll passes its clock to the handoff");
}

}  // namespace

int main()
{
    TestRule();
    TestWiring();
    if (failures)
    {
        std::fprintf(stderr, "test_loot_council_corpse_reach: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("test_loot_council_corpse_reach: ok\n");
    return 0;
}
