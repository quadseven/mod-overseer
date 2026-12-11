"""Every C++ test under tests/ is run by a check.

scripts/check-locally.sh runs C++ tests in two places: run_decisions compiles
every tests/test_*.cpp, and run_adapter compiles
tests/adapter_grind_resource_hold.cpp against the patched playerbots headers.
A tests/*.cpp file named in neither is compiled by nothing and runs nowhere -
tests/WindowContaminationTest.cpp sat like that, unrun, until #1871 - and
nothing would notice a second file in the same state. Its Python counterpart,
test_python_tests_are_wired.py, closes exactly this hole for tests/*.py. This
guard fails for each tests/*.cpp run by no check, unless it is in ALLOWLIST
with a reason, so a gap stays visible and counted.
"""

from pathlib import Path
import fnmatch
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
TESTS = ROOT / "tests"
SCRIPT = ROOT / "scripts/check-locally.sh"
# The glob run_decisions compiles every match of.
DECISIONS_GLOB = "test_*.cpp"

# file name -> one-line reason it is not run by any check.
ALLOWLIST = {
}


def function_body(script_text, name):
    """The body of name() in check-locally.sh."""
    match = re.search(r"^%s\(\) \{\n(.*?)^\}" % re.escape(name), script_text, re.S | re.M)
    if not match:
        raise AssertionError("%s() not found in scripts/check-locally.sh" % name)
    return match.group(1)


def named_files(run_text):
    """tests/<name>.cpp files a check body names explicitly."""
    return set(re.findall(r"tests/([A-Za-z0-9_]+\.cpp)", run_text))


def is_run(name, run_text):
    """Whether a check body runs this test: the decisions glob, or its own name."""
    if fnmatch.fnmatch(name, DECISIONS_GLOB) and "tests/" + DECISIONS_GLOB in run_text:
        return True
    return name in named_files(run_text)


def unwired(test_names, run_text, allowlist):
    """Test file names that no check runs and that are not allowlisted."""
    return sorted(
        name
        for name in test_names
        if name not in allowlist and not is_run(name, run_text)
    )


def test_files(directory):
    return sorted(p.name for p in directory.glob("*.cpp"))


def runner_text_from_repo():
    text = SCRIPT.read_text()
    return function_body(text, "run_decisions") + "\n" + function_body(text, "run_adapter")


class CppTestsAreWiredTest(unittest.TestCase):
    def test_every_cpp_test_is_run_or_allowlisted(self):
        missing = unwired(test_files(TESTS), runner_text_from_repo(), ALLOWLIST)
        self.assertEqual(
            [], missing,
            "not run by scripts/check-locally.sh decisions or adapter; "
            "wire each or add it to ALLOWLIST with a reason: %s" % ", ".join(missing),
        )

    def test_a_new_unwired_cpp_is_caught(self):
        names = ["NewThingTest.cpp", "test_door_inns.cpp"]
        run_text = "for test_src in tests/test_*.cpp; do"
        self.assertEqual(["NewThingTest.cpp"], unwired(names, run_text, {}))

    def test_a_file_is_caught_when_the_decisions_glob_is_gone(self):
        names = ["test_door_inns.cpp"]
        self.assertEqual(names, unwired(names, "for test_src in tests/*.h; do", {}))

    def test_the_adapter_test_is_counted_by_the_adapter_check(self):
        name = "adapter_grind_resource_hold.cpp"
        script_text = SCRIPT.read_text()
        self.assertEqual(
            [name], unwired([name], function_body(script_text, "run_decisions"), {})
        )
        self.assertIn(name, named_files(function_body(script_text, "run_adapter")))

    def test_an_allowlisted_file_is_not_reported(self):
        names = ["NewThingTest.cpp"]
        self.assertEqual([], unwired(names, "", {"NewThingTest.cpp": "reason"}))

    def test_allowlist_entries_have_reasons_and_exist(self):
        existing = set(test_files(TESTS))
        for name, reason in ALLOWLIST.items():
            self.assertTrue(reason.strip(), name)
            self.assertIn(name, existing)


if __name__ == "__main__":
    unittest.main()
