"""Every C++ test under tests/ is run by a local check or allowlisted.

The decisions runner compiles tests/test_*.cpp. The adapter runner compiles
its separately listed source. This guard reads those inputs from the reachable
run_decisions() and run_adapter() functions in scripts/check-locally.sh, so a
new file outside both sets cannot silently remain untested.
"""

from fnmatch import fnmatchcase
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
TESTS = ROOT / "tests"
SCRIPT = ROOT / "scripts/check-locally.sh"

# file name -> one-line reason it is not run by either local check.
ALLOWLIST = {
}

RUNNERS = ("decisions", "adapter")


def function_body(script_text, name):
    """Return one function body from scripts/check-locally.sh."""
    match = re.search(
        rf"^{re.escape(name)}\(\) \{{\n(.*?)^\}}",
        script_text,
        re.S | re.M,
    )
    if not match:
        raise AssertionError(f"{name}() not found in scripts/check-locally.sh")
    return match.group(1)


def active_lines(text):
    """Drop full-line shell comments before inspecting runner inputs."""
    return "\n".join(line for line in text.splitlines() if not line.lstrip().startswith("#"))


def runner_patterns(script_text):
    """Read C++ globs and explicit source paths from invoked runner functions."""
    patterns = []
    for runner in RUNNERS:
        body = function_body(script_text, f"run_{runner}")
        dispatched = re.search(
            rf"^\s*{runner}\)\s+run_{runner}\s+;;",
            script_text,
            re.M,
        )
        if not dispatched:
            continue
        patterns.extend(
            re.findall(r"\btests/[A-Za-z0-9_.*?-]+\.cpp\b", active_lines(body))
        )
    return sorted(set(patterns))


def unwired(test_names, patterns, allowlist):
    """Test source names outside runner patterns and the reasoned allowlist."""
    return sorted(
        name
        for name in test_names
        if name not in allowlist
        and not any(fnmatchcase(f"tests/{name}", pattern) for pattern in patterns)
    )


def test_files(directory):
    return sorted(path.name for path in directory.glob("*.cpp"))


class CppTestsAreWiredTest(unittest.TestCase):
    def test_every_cpp_test_is_run_or_allowlisted(self):
        missing = unwired(test_files(TESTS), runner_patterns(SCRIPT.read_text()), ALLOWLIST)
        self.assertEqual(
            [],
            missing,
            "not run by scripts/check-locally.sh decisions or adapter; "
            "wire each or add it to ALLOWLIST with a reason: %s" % ", ".join(missing),
        )

    def test_a_new_cpp_outside_runner_inputs_is_caught(self):
        patterns = runner_patterns(SCRIPT.read_text())
        missing = unwired(
            ["test_existing.cpp", "adapter_grind_resource_hold.cpp", "orphan.cpp"],
            patterns,
            {},
        )
        self.assertEqual(["orphan.cpp"], missing)

    def test_allowlisted_cpp_is_not_reported(self):
        missing = unwired(["orphan.cpp"], [], {"orphan.cpp": "covered elsewhere"})
        self.assertEqual([], missing)

    def test_decisions_glob_and_adapter_source_are_counted(self):
        patterns = runner_patterns(SCRIPT.read_text())
        self.assertIn("tests/test_*.cpp", patterns)
        self.assertIn("tests/adapter_grind_resource_hold.cpp", patterns)
        self.assertEqual(
            [],
            unwired(["test_example.cpp", "adapter_grind_resource_hold.cpp"], patterns, {}),
        )

    def test_allowlist_entries_have_reasons_and_exist(self):
        existing = set(test_files(TESTS))
        for name, reason in ALLOWLIST.items():
            self.assertTrue(reason.strip(), name)
            self.assertIn(name, existing)


if __name__ == "__main__":
    unittest.main()
