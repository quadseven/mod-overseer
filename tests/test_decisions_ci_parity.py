"""The decisions CI jobs run the lane contract's command and nothing else.

.loom/validation.conf checks a lane change with `bash scripts/check-locally.sh
decisions`. When check.decisions.yml repeated each command inline, the two
drifted: a step CI ran that the contract did not failed only in CI. So every
run step in the workflow must be either a system package install (runner
setup) or exactly that one command. The shards job, the replays job and the
final decisions gate each call that one command with an environment selector,
so it appears exactly three times, once per job, and no inline command may
come back.
"""

from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
WORKFLOW = ROOT / ".github/workflows/check.decisions.yml"
CONTRACT = ROOT / ".loom/validation.conf"
ENTRY = "bash scripts/check-locally.sh decisions"
INSTALL = re.compile(r"^(sudo\s+)?apt-get\s+(update|install)\b")
RUN = re.compile(r"^(\s*)(?:-\s+)?run:\s*(.*)$")


def run_commands(text):
    """Every run: value in the workflow, block scalars joined into one string."""
    lines = text.splitlines()
    commands = []
    index = 0
    while index < len(lines):
        match = RUN.match(lines[index])
        index += 1
        if not match:
            continue
        value = match.group(2).strip()
        if value not in ("|", ">", "|-", ">-"):
            commands.append(value)
            continue
        base = len(lines[index - 1]) - len(lines[index - 1].lstrip())
        block = []
        while index < len(lines):
            line = lines[index]
            if line.strip() and len(line) - len(line.lstrip()) <= base:
                break
            if line.strip():
                block.append(line.strip())
            index += 1
        commands.append("\n".join(block))
    return commands


def is_install(command):
    return all(INSTALL.match(part.strip()) for part in command.split("&&"))


class DecisionsCiParityTest(unittest.TestCase):
    def test_every_run_step_is_an_install_or_the_contract_command(self):
        commands = run_commands(WORKFLOW.read_text())
        extra = [c for c in commands if c != ENTRY and not is_install(c)]
        self.assertEqual([], extra, "run these from run_decisions in scripts/check-locally.sh instead")
        self.assertEqual(3, commands.count(ENTRY), commands)

    def test_shards_replays_and_final_gate_shape(self):
        text = WORKFLOW.read_text()
        shards = text[text.index("  shards:\n"):text.index("  replays:\n")]
        replays = text[text.index("  replays:\n"):text.index("  decisions:\n")]
        final = text[text.index("  decisions:\n"):]
        self.assertIn("fail-fast: false", shards)
        self.assertIn("shard: [1, 2, 3, 4]", shards)
        self.assertIn("count: [4]", shards)
        self.assertIn("OVERSEER_DECISIONS_PART: shard", shards)
        self.assertIn("libsqlite3-dev", shards)
        self.assertNotIn("mysql", shards.lower())
        self.assertEqual(1, text.count("image: mysql:8.4"))
        self.assertIn("OVERSEER_DECISIONS_PART: replays", replays)
        self.assertIn("OVERSEER_MYSQL_REPLAY: \"1\"", replays)
        self.assertRegex(final, r"(?m)^    name: decisions$")
        self.assertRegex(final, r"(?m)^    needs: \[shards, replays\]$")
        self.assertRegex(final, r"(?m)^    if: always\(\)$")
        self.assertIn("OVERSEER_DECISIONS_PART: verify", final)

    def test_decisions_replays_reuse_one_compiled_object(self):
        script = (ROOT / "scripts/check-locally.sh").read_text()
        object_compile = script.index("-c src/overseer_decisions.cpp")
        export = script.index('export OVERSEER_DECISIONS_OBJECT=')
        self.assertLess(object_compile, export)
        for replay in (
            "replay_disenchant.py",
            "replay_door_floor.py",
            "replay_errand_death_owner.py",
            "replay_guild_carry.py",
            "replay_long_navmesh.py",
            "replay_share_retention.py",
            "replay_travel_claim_cache.py",
        ):
            with self.subTest(replay=replay):
                self.assertIn("OVERSEER_DECISIONS_OBJECT", (ROOT / "tests" / replay).read_text())
                if f"tests/{replay}" in script:
                    self.assertLess(export, script.index(f"tests/{replay}"))

    def test_contract_check_is_the_ci_command(self):
        checks = [
            line.split(":", 1)[1].strip()
            for line in CONTRACT.read_text().splitlines()
            if line.startswith("check:")
        ]
        self.assertEqual([ENTRY], checks)

    def test_parser_reads_block_and_inline_steps(self):
        sample = (
            "    steps:\n"
            "      - run: sudo apt-get update && sudo apt-get install -y gcc\n"
            "      - name: x\n"
            "        run: |\n"
            "          set -e\n"
            "          make\n"
            "      - run: bash scripts/check-locally.sh decisions\n"
        )
        commands = run_commands(sample)
        self.assertEqual(
            [
                "sudo apt-get update && sudo apt-get install -y gcc",
                "set -e\nmake",
                ENTRY,
            ],
            commands,
        )
        self.assertTrue(is_install(commands[0]))
        self.assertFalse(is_install(commands[1]))


if __name__ == "__main__":
    unittest.main()
