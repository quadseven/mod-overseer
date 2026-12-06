"""Exercise the native zone predicate after the real playerbot patch applies."""

import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


HERE = Path(__file__).resolve().parent
PATCH = HERE.parent / "patches/mod-playerbots/0031-idle-rpg-avoids-death-loop-zones.patch"
BASE = HERE / "fixtures/death_avoid/NewRpgInfo.h"
TARGET = "src/Ai/World/Rpg/NewRpgInfo.h"
FILES = {
    "NewRpgInfo.h": TARGET,
    "NewRpgBaseAction.cpp": "src/Ai/World/Rpg/Action/NewRpgBaseAction.cpp",
}
ZONE_SCENARIOS = {
    "inside_zone_51_exits_before_grinding",
    "outside_zone_51_does_not_reenter_on_fallback",
    "no_safe_spot_does_not_pick_zone_51",
}


def method_from(header):
    return next((line.strip() for line in header.splitlines() if "bool AllowsZone(" in line), "")


def compile_case(method, folder, label):
    compiler = shutil.which("c++") or shutil.which("g++")
    if compiler is None:
        raise unittest.SkipTest("C++17 compiler required")
    source = folder / f"{label}.cpp"
    source.write_text(
        "#include <unordered_set>\nusing uint32 = unsigned;\n"
        "struct Info { std::unordered_set<uint32> avoidedZones; " + method + " };\n"
        "int main() { Info info; if (!info.AllowsZone(51)) return 1; "
        "info.avoidedZones.insert(51); "
        "if (info.AllowsZone(51) || !info.AllowsZone(47)) return 2; "
        "info.avoidedZones.clear(); return info.AllowsZone(51) ? 0 : 3; }\n"
    )
    binary = folder / label
    result = subprocess.run([compiler, "-std=c++17", str(source), "-o", str(binary)],
                            capture_output=True, text=True, timeout=30)
    return result, binary


def selector_from(source):
    start = source.index("WorldPosition NewRpgBaseAction::SelectRandomGrindPos(Player* bot)")
    end = source.index("WorldPosition NewRpgBaseAction::SelectRandomCampPos(Player* bot)", start)
    return source[start:end]


def replay_selector(source, header, folder, label):
    compiler = shutil.which("c++") or shutil.which("g++")
    if compiler is None:
        raise unittest.SkipTest("C++17 compiler required")
    memory = header[header.index("struct NewRpgDeathMemory"):header.index("struct NewRpgInfo")]
    native_header = (
        "#ifndef PLAYERBOTS_NEWRPGINFO_H\n#define PLAYERBOTS_NEWRPGINFO_H\n"
        "#include <unordered_set>\n" + memory + "\n"
        "struct NewRpgInfo { NewRpgDeathMemory deaths; "
        "std::unordered_set<uint32> avoidedZones; " + method_from(header) + " };\n"
    )
    harness = (HERE / "fixtures/death_memory/replay.cpp").read_text()
    harness = harness.replace("x < 1000 ? 2 : 3", "x < 1000 ? 51 : 3")
    harness = harness.replace("zone = 2;", "zone = 51;")
    extra = """
    { PlayerbotAI brain; Player bot; bot.ai = &brain; bot.x = 250; bot.zone = 51;
      world({100, 1200}); brain.rpgInfo.avoidedZones.insert(51);
      Report("inside_zone_51_exits_before_grinding", Reach(ai, bot) == std::set<int>({1200})); }
    { PlayerbotAI brain; Player bot; bot.ai = &brain; bot.x = 1200; bot.zone = 3;
      world({100, -100}); brain.rpgInfo.avoidedZones.insert(51);
      Report("outside_zone_51_does_not_reenter_on_fallback", Reach(ai, bot) == std::set<int>({-100})); }
    { PlayerbotAI brain; Player bot; bot.ai = &brain; bot.x = 250; bot.zone = 51;
      world({100}); brain.rpgInfo.avoidedZones.insert(51);
      Report("no_safe_spot_does_not_pick_zone_51", Reach(ai, bot).empty()); }
"""
    harness = harness.replace("    return failures ? 1 : 0;", extra + "    return failures ? 1 : 0;")
    cpp = folder / f"selector_{label}.cpp"
    cpp.write_text(harness.replace("// RUNTIME_HEADER", native_header)
                   .replace("// RUNTIME_BODIES", selector_from(source)))
    binary = folder / f"selector_{label}"
    built = subprocess.run([compiler, "-std=c++17", "-w", str(cpp), "-o", str(binary)],
                           capture_output=True, text=True, timeout=90)
    if built.returncode:
        raise AssertionError(built.stderr)
    ran = subprocess.run([str(binary)], capture_output=True, text=True, timeout=10)
    return {line.split(" ", 1)[1]: line.startswith("PASS ")
            for line in ran.stdout.splitlines()}


class NativeAvoidanceReplay(unittest.TestCase):
    def test_patch_is_red_before_it_is_applied_and_green_after(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            target = root / TARGET
            target.parent.mkdir(parents=True)
            target.write_bytes(BASE.read_bytes())
            subprocess.run(["git", "init", "-q"], cwd=root, check=True)
            old_method = method_from(target.read_text())
            subprocess.run(["git", "apply", "--include", TARGET, str(PATCH)],
                           cwd=root, check=True)
            new_method = method_from(target.read_text())
            self.assertFalse(old_method)
            self.assertTrue(new_method)
            red, _ = compile_case(old_method, root, "old")
            self.assertNotEqual(0, red.returncode)
            green, binary = compile_case(new_method, root, "new")
            self.assertEqual(0, green.returncode, green.stderr)
            self.assertEqual(0, subprocess.run([str(binary)], check=False).returncode)

    def test_native_grind_selector_rejects_zone_51_before_and_after_exit(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name, path in FILES.items():
                target = root / path
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes((HERE / "fixtures/death_avoid" / name).read_bytes())
            subprocess.run(["git", "init", "-q"], cwd=root, check=True)
            old_source = (root / FILES["NewRpgBaseAction.cpp"]).read_text()
            subprocess.run(["git", "apply", "--include", TARGET, "--include",
                            FILES["NewRpgBaseAction.cpp"], str(PATCH)],
                           cwd=root, check=True)
            header = (root / TARGET).read_text()
            new_source = (root / FILES["NewRpgBaseAction.cpp"]).read_text()
            old = replay_selector(old_source, header, root, "old")
            new = replay_selector(new_source, header, root, "new")
            self.assertTrue(ZONE_SCENARIOS <= set(old) & set(new))
            self.assertEqual(ZONE_SCENARIOS, {name for name in ZONE_SCENARIOS if not old[name]})
            self.assertEqual([], [name for name, passed in new.items() if not passed])

    def test_both_native_destination_pickers_use_the_contract(self):
        patch = PATCH.read_text()
        self.assertGreaterEqual(patch.count("info && !info->AllowsZone(zoneId)"), 2)
        self.assertGreaterEqual(patch.count("info->AllowsZone(bot->GetZoneId())"), 2)
        self.assertIn("botAI->rpgInfo.avoidedZones.count(bot->GetZoneId())", patch)
        self.assertIn("!botAI->rpgInfo.AllowsZone(map->GetZoneId", patch)
        self.assertIn("object && !info.AllowsZone(object->GetZoneId())", patch)


if __name__ == "__main__":
    unittest.main()
