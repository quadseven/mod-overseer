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

    def test_both_native_destination_pickers_use_the_contract(self):
        patch = PATCH.read_text()
        self.assertGreaterEqual(patch.count("info && !info->AllowsZone(zoneId)"), 2)
        self.assertGreaterEqual(patch.count("info->AllowsZone(bot->GetZoneId())"), 2)
        self.assertIn("botAI->rpgInfo.avoidedZones.count(bot->GetZoneId())", patch)
        self.assertIn("!botAI->rpgInfo.AllowsZone(map->GetZoneId", patch)
        self.assertIn("object && !info.AllowsZone(object->GetZoneId())", patch)


if __name__ == "__main__":
    unittest.main()
