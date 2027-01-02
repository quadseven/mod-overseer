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

    std::string const reach = Between(source, "    static WorldObject* ReachCouncilCorpse(",
                                      "    struct CoreMasterLootPort");
    Expect(!reach.empty(), "ReachCouncilCorpse sits just before the master-loot port");
    Expect(InOrder(reach, {"ObjectAccessor::FindPlayer(ObjectGuid(drop.anchor))",
                           "drop.recipient", "drop.ranked",
                           "FindCouncilSource(*through, ObjectGuid(drop.creature))",
                           "group = through->GetGroup()", "reacher = through"}),
           "the corpse is reached through the anchor, then the recipient and the ranking");
    Expect(reach.find("through->IsInWorld()") != std::string::npos,
           "a member out of the world is skipped, not used to look the corpse up");

    // The port is the production MasterLootPort: it sees the corpse through
    // the reach above, checks the master looter at it, and gives through the
    // core's own master-loot give, mapping the give's why to the three
    // outcomes the hand-over walks.
    std::string const port = Between(source, "    struct CoreMasterLootPort",
                                     "    void GiveCouncilDrops(time_t now)");
    Expect(!port.empty(), "the master-loot port sits just before GiveCouncilDrops(time_t now)");
    Expect(InOrder(port, {"ReachCouncilCorpse(view, group, reacher)", "sight.reacher = reacher->GetName()",
                          "GetMasterLooterGuid()", "IsAtLootRewardDistance(creature)"}),
           "the port sees the corpse and its master looter the way the handoff always did");
    Expect(InOrder(port, {"MasterLootGive(group, creature, drop.slot, target, why)",
                          "why == \"the drop is gone\"", "GiveResult::DropGone",
                          "GiveResult::Refused"}),
           "the port maps the give's why to Given, DropGone or Refused");
    Expect(port.find("ObjectAccessor::FindPlayer(drop.anchor)") == std::string::npos &&
               port.find("ObjectAccessor::FindPlayer(ObjectGuid(drop.anchor))") == std::string::npos,
           "the handoff no longer reaches the corpse through the anchor alone");

    // The handoff itself is the header's delivery step; the module hands it
    // the drop book, the store and the port and keeps only the logs.
    std::string const give =
        Between(source, "    void GiveCouncilDrops(time_t now)", "    void DriveLootCouncil()");
    Expect(!give.empty(), "GiveCouncilDrops(time_t now) sits just before DriveLootCouncil");
    Expect(give.find("OverseerLootCouncil::DeliverDecidedDrops(") != std::string::npos &&
               InOrder(give, {"_councilDrops", "store", "port"}),
           "the handoff is the header's delivery through the store and the port");

    // The rule the corpse waits by now lives where the delivery step is, and
    // the multi-poll behaviour is driven by test_lootcouncil_lifecycle.cpp's
    // corpse-retry scenario; the source pin here is the wiring only.
    std::string const header = Read("src/overseer_loot_council.h");
    Expect(!header.empty(), "src/overseer_loot_council.h is readable");
    Expect(InOrder(header, {"void DeliverDecidedDrops", "OverseerDecisions::LootCouncilCorpseLost(",
                            "corpseAwaySaid",
                            "the corpse was gone before the master looter handed it over",
                            "MarkFailed(", "masterAwaySaid", "HandOverDrop(", "port.TryGive(",
                            "MarkFailed(", "MarkGiven("}),
           "an unreached corpse waits while the rule says so, and only then is marked failed");

    std::string const drive = Between(source, "    void DriveLootCouncil()",
                                      "for (CouncilRollWon const& roll : won)");
    Expect(drive.find("GiveCouncilDrops(now);") != std::string::npos,
           "the council's poll passes its clock to the handoff");
}

// A boss that never dies leaves his reward in a chest. Under master loot its
// opener gets nothing above the threshold, so the council has to hand it out.
void TestChestWiring()
{
    std::string const source = Read("src/mod_overseer.cpp");
    std::string const loot =
        Between(source, "Loot* CouncilLootOf(WorldObject* source)", "void NoteCouncilLoot(");
    Expect(InOrder(loot, {"ToCreature()", "&creature->loot", "ToGameObject()", "&chest->loot",
                          "guid.IsGameObject()", "ObjectAccessor::GetGameObject(through, guid)",
                          "ObjectAccessor::GetCreature(through, guid)"}),
           "the council finds a chest and its loot as it finds a corpse");

    std::string const hook =
        Between(source, "void OnPlayerBeforeSendLoot(", "class OverseerDoorScript");
    Expect(InOrder(hook, {"lootGuid.IsGameObject()", "TakeChestLoot(",
                          "NoteCouncilChest(player, lootGuid)"}),
           "a chest is shown to the council when its window opens");
    std::string const chest =
        Between(source, "void NoteCouncilChest(", "what an equip displaced");
    Expect(InOrder(chest, {"GAMEOBJECT_TYPE_CHEST", "chest.groupLootRules",
                           "NoteCouncilLoot(opener, chest)"}),
           "only a chest under group rules is the council's");

    std::string const note =
        Between(source, "void NoteCouncilLoot(", "void NoteCouncilChest(");
    Expect(InOrder(note, {"GetLootMethod() != MASTER_LOOT", "g_councilRoster.count(",
                          "noted.creature == killed->GetGUID()", "g_councilKills.push_back("}),
           "only a family's raid under master loot is noted, and each source once");
    Expect(source.find("return known.creature == kill.creature;") != std::string::npos,
           "a chest opened again while the council has it is not taken up twice");
}

}  // namespace

int main()
{
    TestRule();
    TestWiring();
    TestChestWiring();
    if (failures)
    {
        std::fprintf(stderr, "test_loot_council_corpse_reach: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("test_loot_council_corpse_reach: ok\n");
    return 0;
}
