"""Ask a player for its threat victim, with and without patch 0035 (#2011).

The core asserts that a unit whose current victim is asked for is a creature,
and a failed assert ends the server. The harness compiles the real text of both
callers in mod-playerbots against stand-ins whose threat list throws where the
core asserts: once as pinned and once with the patch. No realm, database or
network is used.
"""

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
PATCH = (
    HERE.parent
    / "patches/mod-playerbots/0035-a-player-is-never-asked-for-its-threat-victim.patch"
)
FIXTURES = HERE / "fixtures/threat_victim_guard"
FLEE = "src/Ai/Base/Actions/MovementActions.cpp"
TANK = "src/Ai/Base/Value/TankTargetValue.cpp"

HARNESS = r"""
#include <iostream>
#include <stdexcept>
#include <string>

struct Player;
struct Unit;
struct ThreatManager
{
    Unit* owner = nullptr;
    Unit* current = nullptr;
    float GetThreat(Unit const*) const { return 5.0f; }
    bool CanHaveThreatList() const;
    Unit* GetCurrentVictim();
};
struct Unit
{
    bool creature = true;
    Unit* attacks = nullptr;
    ThreatManager threat;
    Unit() { threat.owner = this; }
    bool IsAlive() const { return true; }
    bool CanHaveThreatList() const { return creature; }
    ThreatManager& GetThreatMgr() { return threat; }
    Unit* GetVictim() const { return attacks; }
    Player* ToPlayer();
};
struct Player : Unit
{
    bool mainTank = false;
    Player() { creature = false; }
};
Player* Unit::ToPlayer() { return creature ? nullptr : static_cast<Player*>(this); }
bool ThreatManager::CanHaveThreatList() const { return owner->creature; }
Unit* ThreatManager::GetCurrentVictim()
{
    // GetCurrentVictim -> UpdateVictim -> ProcessAIUpdates:
    // ASSERT_NOTNULL(_owner->ToCreature())
    if (!owner->creature)
        throw std::runtime_error("the core asserts");
    return current;
}

struct PlayerbotAI
{
    Player bot;
    Player* GetBot() { return &bot; }
    static bool IsMainTank(Player* player) { return player->mainTank; }
};
struct Tank
{
    PlayerbotAI* botAI;
    Unit* result = nullptr;
    float minThreat = 0;
    // CHECK_ATTACKER
};

Unit* FleeVictim(Unit* target)
{
    // FLEE_VICTIM
    return currentVictim;
}

int main(int, char** argv)
{
    std::string const caller = argv[1], kind = argv[2];
    PlayerbotAI ai;
    Player mainTank;
    mainTank.mainTank = true;
    Unit creature;
    Player enemy;
    creature.threat.current = &mainTank;
    creature.attacks = &ai.bot;  // not what the threat list says
    enemy.attacks = &mainTank;
    Unit* target = kind == "player" ? static_cast<Unit*>(&enemy) : &creature;
    try
    {
        if (caller == "flee")
            std::cout << (FleeVictim(target) == &mainTank ? "main tank" : "other");
        else
        {
            Tank tank{&ai};
            Unit first;
            tank.result = &first;
            tank.minThreat = 9;
            tank.CheckAttacker(target, &target->GetThreatMgr());
            std::cout << (tank.result == &first ? "left to the main tank" : "taken");
        }
    }
    catch (std::runtime_error const& error)
    {
        std::cout << error.what();
    }
    return 0;
}
"""


def function(source, signature):
    """The text of one function, from its signature to its closing brace."""
    start = source.index(signature)
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def build(temp, patched):
    tree = temp / ("patched" if patched else "pinned")
    shutil.copytree(FIXTURES / "src", tree / "src")
    if patched:
        subprocess.run(
            ["git", "apply", "--whitespace=error", str(PATCH)],
            cwd=tree,
            check=True,
            timeout=10,
            env={**os.environ, "GIT_CEILING_DIRECTORIES": str(temp)},
        )
    flee = (tree / FLEE).read_text()
    start = flee.index("    Unit* currentVictim =")
    victim = flee[start : flee.index(";", start) + 1]
    check = function((tree / TANK).read_text(), "void CheckAttacker(")
    code = HARNESS.replace("// FLEE_VICTIM", victim).replace(
        "// CHECK_ATTACKER", check.replace(" override", "", 1)
    )
    replay = tree / "replay.cpp"
    replay.write_text(code)
    binary = tree / "replay"
    subprocess.run(
        [
            os.environ.get("CXX", "c++"),
            "-std=c++20",
            "-Wall",
            "-Wextra",
            "-Werror",
            str(replay),
            "-o",
            str(binary),
        ],
        check=True,
        timeout=60,
    )
    return binary


class ThreatVictimGuard(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = Path(
            cls.enterClassContext(tempfile.TemporaryDirectory(prefix="threat-victim-"))
        )
        cls.pinned = build(temp, patched=False)
        cls.patched = build(temp, patched=True)

    def answer(self, binary, caller, kind):
        return subprocess.check_output([binary, caller, kind], text=True, timeout=5)

    def test_the_pinned_callers_end_the_server_on_a_player(self):
        for caller in ("flee", "tank"):
            with self.subTest(caller=caller):
                self.assertEqual(
                    self.answer(self.pinned, caller, "player"), "the core asserts"
                )

    def test_a_player_is_asked_whom_it_attacks(self):
        self.assertEqual(self.answer(self.patched, "flee", "player"), "main tank")
        self.assertEqual(
            self.answer(self.patched, "tank", "player"), "left to the main tank"
        )

    def test_a_creature_is_still_read_from_its_threat_list(self):
        for binary in (self.pinned, self.patched):
            self.assertEqual(self.answer(binary, "flee", "creature"), "main tank")
            self.assertEqual(
                self.answer(binary, "tank", "creature"), "left to the main tank"
            )


if __name__ == "__main__":
    unittest.main()
