"""The decisions shards cover the folder's whole test list once each.

scripts/decisions_shards.py reads tests/test_*.cpp (plus the legacy
WindowContaminationTest.cpp) from the folder at run time and cuts the list
into equal-length shards. These tests prove the partition is total and
disjoint for the repository's current folder, that the measured weights give
equal shard lengths, that a new test gets a place, and that a shard with no
test is refused.
"""

from __future__ import annotations

import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SHARDS_PY = ROOT / "scripts" / "decisions_shards.py"
COSTS = ROOT / "scripts" / "decisions_shard_costs.json"


def load_module():
    spec = importlib.util.spec_from_file_location("decisions_shards", SHARDS_PY)
    module = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(module)
    return module


class DecisionsShardsTest(unittest.TestCase):
    def setUp(self):
        self.module = load_module()
        self.names = self.module.discover_tests(ROOT / "tests")
        self.costs = self.module.load_costs(COSTS)

    def test_list_is_read_from_the_tests_folder(self):
        folder = ROOT / "tests"
        expected = sorted(path.name for path in folder.glob("test_*.cpp"))
        if (folder / "WindowContaminationTest.cpp").is_file():
            expected.append("WindowContaminationTest.cpp")
        self.assertEqual(expected, self.names)
        self.assertIn("WindowContaminationTest.cpp", self.names)

    def test_shards_together_are_the_whole_list_once_each(self):
        shards, _loads = self.module.plan(self.names, 4, self.costs)
        flattened = [name for shard in shards for name in shard]
        self.assertEqual(len(self.names), len(flattened))
        self.assertEqual(set(self.names), set(flattened))
        self.assertTrue(all(shard for shard in shards), "a shard has no test")

    def test_shards_have_equal_length_from_measured_costs(self):
        _shards, loads = self.module.plan(self.names, 4, self.costs)
        self.assertLessEqual(max(loads) - min(loads), 1.0, loads)

    def test_a_new_test_gets_a_shard_and_nothing_is_dropped(self):
        extra = "test_new_thing.cpp"
        shards, _loads = self.module.plan(self.names + [extra], 4, self.costs)
        flattened = [name for shard in shards for name in shard]
        self.assertIn(extra, flattened)
        self.assertEqual(len(self.names) + 1, len(flattened))
        self.assertEqual(set(self.names) | {extra}, set(flattened))

    def test_a_shard_with_no_test_is_refused(self):
        with self.assertRaises(ValueError):
            self.module.plan(self.names[:1], 4, self.costs)
        with tempfile.TemporaryDirectory() as tmp:
            tests = Path(tmp) / "tests"
            tests.mkdir()
            (tests / "test_only.cpp").write_text("int main() { return 0; }\n")
            result = subprocess.run(
                [
                    sys.executable,
                    "-B",
                    str(SHARDS_PY),
                    "--tests-dir",
                    str(tests),
                    "--shard",
                    "1",
                    "--count",
                    "4",
                    "--costs",
                    str(COSTS),
                ],
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertNotEqual(0, result.returncode, result.stdout)
            self.assertIn("empty", result.stderr)

    def test_check_locally_uses_the_json_costs_and_missing_costs_are_refused(self):
        script = (ROOT / "scripts" / "check-locally.sh").read_text()
        self.assertIn("--costs scripts/decisions_shard_costs.json", script)
        self.assertNotIn("decisions_shard_costs.tsv", script)
        self.assertTrue(COSTS.is_file())
        with tempfile.TemporaryDirectory() as tmp:
            missing = Path(tmp) / "missing.json"
            result = subprocess.run(
                [
                    sys.executable,
                    "-B",
                    str(SHARDS_PY),
                    "--tests-dir",
                    str(ROOT / "tests"),
                    "--shard",
                    "1",
                    "--count",
                    "4",
                    "--costs",
                    str(missing),
                ],
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertNotEqual(0, result.returncode, result.stdout)
            self.assertIn("costs file not found", result.stderr)

    def test_invalid_shard_number_is_refused(self):
        result = subprocess.run(
            [
                sys.executable,
                "-B",
                str(SHARDS_PY),
                "--tests-dir",
                str(ROOT / "tests"),
                "--shard",
                "5",
                "--count",
                "4",
                "--costs",
                str(COSTS),
            ],
            capture_output=True,
            text=True,
            timeout=30,
        )
        self.assertNotEqual(0, result.returncode)


if __name__ == "__main__":
    unittest.main()
