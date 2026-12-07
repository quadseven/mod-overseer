"""Run the patched warlock retreat trigger body against pinned playerbots source.

The pinned fixtures are exact files from MODULE_SHA in realm-pins.env. The
patch is applied to a temporary checkout; the harness compiles the extracted
trigger body and checks combat, pet state, and resource boundaries. Registration
and action priority are checked in the patched source. Removing the patch
fails the replay because the trigger body and wiring are absent.
"""

import os
import re
import shlex
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "tests/fixtures/warlock_retreat"
PATCH = ROOT / "patches/mod-playerbots/0032-warlock-retreat-without-pet.patch"
WARLOCK = Path("src/Ai/Class/Warlock")
FILES = [
    WARLOCK / "WarlockTriggers.h",
    WARLOCK / "WarlockTriggers.cpp",
    WARLOCK / "WarlockAiObjectContext.cpp",
    WARLOCK / "Strategy/GenericWarlockStrategy.cpp",
]
SIGNATURE = "bool WarlockRetreatTrigger::IsActive()"

HARNESS = r"""
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using uint8 = uint8_t;
struct Pet { bool alive; bool IsAlive() const { return alive; } };
struct Bot {
    bool combat;
    Pet* pet;
    bool IsInCombat() const { return combat; }
    Pet* GetPet() const { return pet; }
};
struct Config { uint32_t MediumHealth = 65, LowMana = 15; };
static Config sPlayerbotAIConfig;
static int health, mana;
template <typename T> T Read(char const* name) {
    if (!std::strcmp(name, "health")) return static_cast<T>(health);
    if (!std::strcmp(name, "mana")) return static_cast<T>(mana);
    std::abort();
}
#define AI_VALUE2(type, name, param) Read<type>(name)
struct WarlockRetreatTrigger { Bot* bot; bool IsActive(); };
BODY
int main(int argc, char** argv) {
    if (argc != 6) return 2;
    Pet pet{std::atoi(argv[3]) != 0};
    Bot bot{std::atoi(argv[1]) != 0, std::atoi(argv[2]) ? &pet : nullptr};
    health = std::atoi(argv[4]);
    mana = std::atoi(argv[5]);
    WarlockRetreatTrigger trigger{&bot};
    std::printf("%d\n", trigger.IsActive() ? 1 : 0);
}
"""


def extract(source):
    start = source.index(SIGNATURE)
    brace = source.index("{", start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


class WarlockRetreatReplay(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        cls.root = Path(cls.temp.name)
        if SIGNATURE in (FIXTURE / WARLOCK / "WarlockTriggers.cpp").read_text():
            raise RuntimeError("pinned fixture already contains the retreat trigger")
        for file in FILES:
            target = cls.root / file
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(FIXTURE / file, target)
        applied = subprocess.run(
            ["git", "apply", str(PATCH)], cwd=cls.root,
            capture_output=True, text=True, check=False, timeout=15,
        )
        if applied.returncode:
            raise RuntimeError("patch does not apply to pinned fixture: " + applied.stderr)
        source = (cls.root / WARLOCK / "WarlockTriggers.cpp").read_text()
        harness = cls.root / "replay.cpp"
        harness.write_text(HARNESS.replace("BODY", extract(source)))
        cls.binary = cls.root / "replay"
        compiled = subprocess.run(
            shlex.split(os.environ.get("CXX", "g++")) +
            ["-std=c++17", "-Wall", "-Wextra", "-Werror", str(harness), "-o", str(cls.binary)],
            capture_output=True, text=True, check=False, timeout=600,
        )
        if compiled.returncode:
            raise RuntimeError("trigger body does not compile: " + compiled.stderr)

    def fires(self, combat, pet_present, pet_alive, health, mana):
        result = subprocess.run(
            [str(self.binary), str(int(combat)), str(int(pet_present)),
             str(int(pet_alive)), str(health), str(mana)],
            capture_output=True, text=True, check=True, timeout=15,
        )
        return result.stdout.strip() == "1"

    def test_danger_and_recovery(self):
        for present, alive in [(False, False), (True, False)]:
            self.assertTrue(self.fires(True, present, alive, 65, 100))
            self.assertTrue(self.fires(True, present, alive, 100, 15))
            self.assertTrue(self.fires(True, present, alive, 25, 5))
            self.assertFalse(self.fires(False, present, alive, 25, 5))
            self.assertFalse(self.fires(True, present, alive, 66, 16))
        self.assertFalse(self.fires(True, True, True, 25, 5))

    def test_registered_and_prioritized(self):
        header = (self.root / WARLOCK / "WarlockTriggers.h").read_text()
        context = (self.root / WARLOCK / "WarlockAiObjectContext.cpp").read_text()
        strategy = (self.root / WARLOCK / "Strategy/GenericWarlockStrategy.cpp").read_text()
        self.assertIn("class WarlockRetreatTrigger : public Trigger", header)
        self.assertIn('creators["warlock retreat"] = &WarlockTriggerFactoryInternal::warlock_retreat;', context)
        self.assertIn("return new WarlockRetreatTrigger(botAI);", context)
        match = re.search(r'new TriggerNode\("warlock retreat", \{ NextAction\("flee with pet", ([0-9.]+)f\) \}\)', strategy)
        self.assertIsNotNone(match)
        self.assertGreater(float(match.group(1)), 95.0)
        self.assertLess(float(match.group(1)), 99.0)


if __name__ == "__main__":
    unittest.main()
