/*
 * A boss that dies by nobody's blow (wow-overseer issue 2741). The core calls
 * OnPlayerCreatureKill for a player's killing blow and
 * OnPlayerCreatureKilledByPet for a pet's or a totem's, and for no other death.
 * A boss that ends its own life, or falls to a guardian's blow, therefore had
 * no boss_kill row, no first clear, and a filled corpse the loot council never
 * looked at.
 *
 * The rule is pinned here: a death is booked by the third hook exactly when
 * neither kill hook ran. The wiring is pinned in the source, since Creature,
 * Group and the script hooks cannot be linked by this harness.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>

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

std::string Between(std::string const& text, char const* from, char const* to)
{
    std::size_t const start = text.find(from);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find(to, start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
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

void TestRule()
{
    using OverseerDecisions::KillHookRan;
    Expect(KillHookRan(true, false, true), "a player's blow has its hook");
    Expect(KillHookRan(false, true, true), "a player's pet or totem has its hook");
    Expect(!KillHookRan(false, false, false),
           "a boss that dies by its own spell, or by nobody, has none");
    Expect(!KillHookRan(false, false, true), "a player's guardian has none");
    Expect(!KillHookRan(false, true, false), "a creature's pet has none that names a player");
}

void TestWiring()
{
    std::string const src = Read("src/mod_overseer.cpp");
    std::string const hook =
        Between(src, "class OverseerDeathScript : public UnitScript", "\n};\n");
    Expect(hook.find("UNITHOOK_ON_UNIT_DEATH,") != std::string::npos,
           "the script is subscribed to the death hook");
    Expect(InOrder(hook,
                   {"void OnUnitDeath(Unit* unit, Unit* killer) override",
                    "unit->ToCreature()", "IsDungeon()", "OverseerDecisions::KillHookRan(",
                    "return;", "DeathLootPlayer(", "return;", "NoteCouncilLoot(",
                    "RecordBossKill("}),
           "a dungeon creature's death that no kill hook saw is booked, and no other");
    Expect(src.find("new OverseerDeathScript();") != std::string::npos,
           "the script is registered");

    std::string const who = Between(src, "Player* DeathLootPlayer(Creature* killed)", "\n}\n");
    Expect(InOrder(who, {"GetLootRecipient()", "IsInMap(killed)", "GetLootRecipientGroup()",
                         "IsInMap(killed)", "return nullptr;"}),
           "the death is booked on the loot recipient, or on a member of its group in the map");

    // The two kill hooks still book their own kills, under the killer's name.
    for (char const* signature :
         {"void OnPlayerCreatureKill(Player* killer, Creature* killed) override",
          "void OnPlayerCreatureKilledByPet(Player* owner, Creature* killed) override"})
    {
        std::string const body = Between(src, signature, "\n    }\n");
        Expect(InOrder(body, {"NoteCouncilLoot(", "RecordBossKill("}),
               "each kill hook books the council and the boss");
    }
}

}  // namespace

int main()
{
    TestRule();
    TestWiring();
    if (failures)
    {
        std::fprintf(stderr, "test_boss_death_no_hook_saw: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("test_boss_death_no_hook_saw: ok\n");
    return 0;
}
