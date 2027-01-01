"""build.yml restores the ccache read-only on pull requests and saves only on main.

A pull request whose base commit has no saved cache yet used to write about
430 MB into its own cache corner because the combined cache action saves on a
miss. That entry is unreadable outside that pull request and the repository's
shared cache budget is already at its limit, so pull requests must use the
restore-only action and main or manual runs keep the combined action, both at
the same place before the buildkit-cache-dance step so the save post-hook still
runs after the extraction post-hook. The key and restore prefix (ending with a dash so the old fixed key cannot
win an exact restore-key match) must match between both steps, and no
sloppiness option may be added.
"""

from __future__ import annotations

from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
WORKFLOW = ROOT / ".github/workflows/build.yml"
DANCE = "Inject/extract ccache via buildkit-cache-dance"
PR_STEP = "Restore ccache for pull requests (never saves)"
MAIN_STEP = "Restore/save ccache on main (BuildKit cache-mount contents)"
KEY = "key: buildx-ccache-${{ env.CORE_SHA }}-${{ env.MODULE_SHA }}-${{ github.event.pull_request.base.sha || github.sha }}"
PREFIX = "buildx-ccache-${{ env.CORE_SHA }}-${{ env.MODULE_SHA }}-"


def step_block(text: str, name: str) -> str:
    marker = "      - name: " + name + "\n"
    start = text.index(marker)
    rest = text[start:]
    match = re.search(r"(?m)^      - ", rest[1:])
    end = match.start() + 1 if match else len(rest)
    return rest[:end]


class BuildCcacheSplitTest(unittest.TestCase):
    def setUp(self):
        self.text = WORKFLOW.read_text()
        self.pr = step_block(self.text, PR_STEP)
        self.main = step_block(self.text, MAIN_STEP)

    def test_pull_request_step_is_restore_only(self):
        self.assertIn("uses: actions/cache/restore@0057852bfaa89a56745cba8c7296529d2fc39830", self.pr)
        self.assertNotRegex(self.pr, r"uses: actions/cache@")
        self.assertIn("if: github.event_name == 'pull_request'", self.pr)

    def test_main_step_is_the_combined_cache_action(self):
        self.assertIn("uses: actions/cache@0057852bfaa89a56745cba8c7296529d2fc39830", self.main)
        self.assertNotIn("actions/cache/restore@", self.main)
        self.assertIn("if: github.event_name != 'pull_request'", self.main)

    def test_both_steps_share_key_and_restore_prefix(self):
        for block in (self.pr, self.main):
            with self.subTest(block=block.splitlines()[0]):
                self.assertIn(KEY, block)
                self.assertIn("restore-keys: |", block)
                restore = block.split("restore-keys: |", 1)[1]
                restore_keys = [line.strip() for line in restore.splitlines() if "buildx-ccache-" in line]
                self.assertEqual([PREFIX], restore_keys)
                self.assertTrue(all(key.endswith("-") for key in restore_keys))
                self.assertIn("path: /tmp/buildkit-ccache-mount", block)

    def test_both_steps_come_before_the_dance_so_save_follows_extraction(self):
        dance = self.text.index(DANCE)
        self.assertLess(self.text.index(PR_STEP), dance)
        self.assertLess(self.text.index(MAIN_STEP), dance)
        self.assertLess(self.text.index("uses: actions/cache@0057852bfaa89a56745cba8c7296529d2fc39830"), dance)

    def test_no_ccache_sloppiness_is_added(self):
        self.assertNotIn("CCACHE_SLOPPINESS", self.text)
        self.assertNotIn("CCACHE_COMPILERCHECK", self.text)


if __name__ == "__main__":
    unittest.main()
