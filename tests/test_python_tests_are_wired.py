"""Every Python test under tests/ is run by the decisions check.

check.decisions.yml runs only `scripts/check-locally.sh decisions`, and that
function lists its Python tests one by one. A test file added without a line
there passes once and then never runs again. This guard fails for each
tests/test_*.py or tests/replay_*.py whose file name is named nowhere in the
decisions function or in a workflow file, unless it is in ALLOWLIST with a
reason or a tests/test_*.cpp wrapper in the compile loop runs it, so a gap
stays visible and counted.
"""

from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
TESTS = ROOT / "tests"
SCRIPT = ROOT / "scripts/check-locally.sh"
WORKFLOWS = ROOT / ".github/workflows"
TEST_NAME = re.compile(r"^(test|replay)_.*\.py$")

# file name -> one-line reason it is not run by the decisions check.
ALLOWLIST = {
}

# A tests/test_*.cpp wrapper runs one Python test from inside the compile
# loop, which is how a Python test can be wired without a line in
# run_decisions() (#1869). The wrapper has to branch on that call's result, or
# the loop would run a red replay and call it a pass, so only a call compared
# to 0 counts. The comparison is read off each call's own match span, not off
# the wrapper as a whole: a wrapper may make other system calls, and neither
# a branched call elsewhere in the file nor a branched call to the same
# script blesses a blind one.
WRAPPER_CALL = re.compile(r'std::system\(\s*"python3 -B tests/([^"]+)"\s*\)')
WRAPPER_BRANCHED = re.compile(
    r'std::system\(\s*"python3 -B tests/([^"]+)"\s*\)\s*(?:==|!=)\s*0'
)


def decisions_function(script_text):
    """The body of run_decisions() in check-locally.sh."""
    match = re.search(r"^run_decisions\(\) \{\n(.*?)^\}", script_text, re.S | re.M)
    if not match:
        raise AssertionError("run_decisions() not found in scripts/check-locally.sh")
    return match.group(1)


def unwired(test_names, run_text, allowlist, wrapped=()):
    """Test file names that appear nowhere in run_text and are not allowlisted."""
    return sorted(
        name
        for name in test_names
        if name not in allowlist and name not in run_text and name not in wrapped
    )


def wrapper_report(entries, existing):
    """Map each Python test to the compile-loop wrappers that branch on its own
    call's result, list the wrappers naming a script this repository does not
    have, and list the calls made without a branch.

    entries are (file name, text) pairs; existing is the set of file names
    present in tests/. A call that is not compared to 0 is not a caller: the
    loop would run a red script and call it a pass.
    """
    wrapped = {}
    missing = []
    blind = []
    for name, text in entries:
        for match in WRAPPER_CALL.finditer(text):
            script = match.group(1)
            if script not in existing:
                missing.append("%s -> %s" % (name, script))
            elif WRAPPER_BRANCHED.match(text, match.start()):
                wrapped.setdefault(script, []).append(name)
            else:
                blind.append("%s -> %s" % (name, script))
    return wrapped, sorted(missing), sorted(blind)


def wrapper_entries(directory):
    """(file name, text) for every file the compile loop builds, read in
    parallel: the fleet's clone sits on a network mount where six hundred
    serial reads measured half a minute, while the loop itself reads them one
    at a time only to compile them."""
    paths = sorted(directory.glob("test_*.cpp"))
    with ThreadPoolExecutor(max_workers=8) as pool:
        texts = list(pool.map(Path.read_text, paths))
    return [(path.name, text) for path, text in zip(paths, texts, strict=True)]


_REPO_WRAPPERS = None


def repo_wrapper_entries():
    """The compile loop's wrapper entries, read once per run."""
    global _REPO_WRAPPERS
    if _REPO_WRAPPERS is None:
        _REPO_WRAPPERS = wrapper_entries(TESTS)
    return _REPO_WRAPPERS


def repo_wrapper_report():
    """(wrapped, missing, blind) over the repository's own wrappers and Python
    files."""
    existing = {path.name for path in TESTS.glob("*.py")}
    return wrapper_report(repo_wrapper_entries(), existing)


def test_files(directory):
    return sorted(p.name for p in directory.glob("*.py") if TEST_NAME.match(p.name))


def run_text_from_repo():
    text = decisions_function(SCRIPT.read_text())
    for workflow in sorted(WORKFLOWS.glob("*.y*ml")):
        text += "\n" + workflow.read_text()
    return text


class PythonTestsAreWiredTest(unittest.TestCase):
    def test_every_python_test_is_run_or_allowlisted(self):
        wrapped, _missing, _blind = repo_wrapper_report()
        missing = unwired(test_files(TESTS), run_text_from_repo(), ALLOWLIST, wrapped)
        self.assertEqual(
            [], missing,
            "not run by scripts/check-locally.sh decisions, a workflow, or a "
            "tests/test_*.cpp wrapper; wire each or add it to ALLOWLIST with a "
            "reason: %s" % ", ".join(missing),
        )

    def test_a_new_unwired_replay_is_caught(self):
        names = ["replay_new_thing.py", "replay_door_floor.py"]
        run_text = "python3 -B tests/replay_door_floor.py"
        self.assertEqual(["replay_new_thing.py"], unwired(names, run_text, {}))

    def test_an_allowlisted_file_is_not_reported(self):
        names = ["replay_new_thing.py"]
        self.assertEqual([], unwired(names, "", {"replay_new_thing.py": "reason"}))

    def test_helper_modules_are_not_tests(self):
        self.assertIsNone(TEST_NAME.match("helper.py"))
        self.assertIsNotNone(TEST_NAME.match("replay_x.py"))
        self.assertIsNotNone(TEST_NAME.match("test_x.py"))

    def test_allowlist_entries_have_reasons_and_exist(self):
        existing = set(test_files(TESTS))
        for name, reason in ALLOWLIST.items():
            self.assertTrue(reason.strip(), name)
            self.assertIn(name, existing)

    def test_a_wrapper_counts_as_the_caller(self):
        entries = [
            (
                "test_wrapper.cpp",
                'if (std::system("python3 -B tests/replay_new_thing.py") == 0)\n'
                "    return EXIT_SUCCESS;\n"
                "    return EXIT_FAILURE;\n",
            )
        ]
        wrapped, missing, blind = wrapper_report(entries, {"replay_new_thing.py"})
        self.assertEqual(["replay_new_thing.py"], sorted(wrapped))
        self.assertEqual([], missing)
        self.assertEqual([], blind)
        self.assertEqual([], unwired(["replay_new_thing.py"], "", {}, wrapped))

    def test_a_call_that_is_not_branched_on_is_not_a_caller(self):
        # The script's failure has to be branched on: a wrapper that runs the
        # script and then returns 1 for its own reasons would pass a red
        # replay, so it is not a caller.
        entries = [
            (
                "test_wrapper.cpp",
                'std::system("python3 -B tests/replay_new_thing.py");\n'
                "    return 1;\n",
            )
        ]
        wrapped, missing, blind = wrapper_report(entries, {"replay_new_thing.py"})
        self.assertEqual({}, wrapped)
        self.assertEqual([], missing)
        self.assertEqual(["test_wrapper.cpp -> replay_new_thing.py"], blind)
        self.assertEqual(
            ["replay_new_thing.py"], unwired(["replay_new_thing.py"], "", {}, wrapped)
        )

    def test_one_branched_call_does_not_bless_a_blind_one(self):
        # A wrapper may make several system calls; the branch has to be bound
        # to the call that names the script, or the blind call would inherit
        # the credit of the branched one.
        entries = [
            (
                "test_wrapper.cpp",
                'if (std::system("python3 -B tests/replay_branched.py") == 0)\n'
                "    return EXIT_SUCCESS;\n"
                '    std::system("python3 -B tests/replay_blind.py");\n'
                "    return EXIT_FAILURE;\n",
            )
        ]
        wrapped, missing, blind = wrapper_report(
            entries, {"replay_branched.py", "replay_blind.py"}
        )
        self.assertEqual(["replay_branched.py"], sorted(wrapped))
        self.assertEqual([], missing)
        self.assertEqual(["test_wrapper.cpp -> replay_blind.py"], blind)
        self.assertEqual(
            ["replay_blind.py"],
            unwired(
                ["replay_branched.py", "replay_blind.py"], "", {}, wrapped
            ),
        )

    def test_a_blind_repeat_of_a_branched_script_is_still_blind(self):
        # The branch is bound to the call's own span, not to the script's
        # name: both calls here name the same script, so a check on the
        # wrapper or on the name would credit the blind repeat with the
        # branched call's comparison.
        entries = [
            (
                "test_wrapper.cpp",
                'if (std::system("python3 -B tests/replay_twice.py") == 0)\n'
                "    return EXIT_SUCCESS;\n"
                '    std::system("python3 -B tests/replay_twice.py");\n'
                "    return EXIT_FAILURE;\n",
            )
        ]
        wrapped, missing, blind = wrapper_report(entries, {"replay_twice.py"})
        self.assertEqual(["replay_twice.py"], sorted(wrapped))
        self.assertEqual([], missing)
        self.assertEqual(["test_wrapper.cpp -> replay_twice.py"], blind)
        self.assertEqual([], unwired(["replay_twice.py"], "", {}, wrapped))

    def test_a_wrapper_naming_a_missing_script_is_reported(self):
        entries = [
            (
                "test_typo.cpp",
                'std::system("python3 -B tests/replay_typo.py") == 0'
                " ? EXIT_SUCCESS : EXIT_FAILURE;\n",
            )
        ]
        wrapped, missing, blind = wrapper_report(entries, set())
        self.assertEqual(["test_typo.cpp -> replay_typo.py"], missing)
        self.assertEqual({}, wrapped)
        self.assertEqual([], blind)

    def test_every_wrapper_in_this_repository_names_a_script_it_has(self):
        wrapped, missing, _blind = repo_wrapper_report()
        self.assertEqual(
            [], missing,
            "these wrappers run a script tests/ does not have: %s" % ", ".join(missing),
        )
        self.assertTrue(wrapped, "no tests/test_*.cpp wrapper runs a Python test")

    def test_no_wrapper_in_this_repository_runs_a_test_blindly(self):
        _wrapped, _missing, blind = repo_wrapper_report()
        self.assertEqual(
            [],
            blind,
            "these calls run a Python test without branching on their result: %s"
            % ", ".join(blind),
        )


if __name__ == "__main__":
    unittest.main()
