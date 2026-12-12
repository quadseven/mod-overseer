"""Apply the watch state schema and the module's real writer SQL to the CI MySQL
service, and read each row back with the query the site runs (#1889)."""

import json
import os
import subprocess
import sys
from pathlib import Path

MIGRATION = (
    Path(__file__).resolve().parents[1]
    / "data/sql/characters/base/2026_12_11_00_overseer_watch_state.sql"
)

# The site's own read of the row, column for column.
SITE_READ = (
    "SELECT watcher, target, target_guild, zone, subzone, map_id, instance_id, "
    "attached, attached_since, last_replace_reason, refusal_reason "
    "FROM overseer_watch_state WHERE watcher = 'Watcher';"
)


def replay(emitter: str) -> None:
    statements = subprocess.check_output(
        [emitter, "sql"], text=True, timeout=30
    ).splitlines()
    assert len(statements) == 5, statements

    migration = MIGRATION.read_text(encoding="ascii")
    lines = [
        "DROP DATABASE IF EXISTS overseer_replay_watch_state;",
        "CREATE DATABASE overseer_replay_watch_state; USE overseer_replay_watch_state;",
        migration,
        migration,
    ]
    for statement in statements:
        lines.append(statement + ";")
        lines.append(SITE_READ)
    lines.append("DROP DATABASE overseer_replay_watch_state;")
    script = "\n".join(lines)

    mysql = json.loads(
        os.environ.get(
            "MYSQL_REPLAY_COMMAND",
            '["mysql","--protocol=TCP","--host=127.0.0.1","--user=root"]',
        )
    )
    observed = subprocess.check_output(
        [*mysql, "--batch", "--skip-column-names"], input=script, text=True, timeout=60
    )
    place = "Alpha\tExample Guild\tUn'Goro Crater\tFire Plume Ridge\t1\t0"
    expected = [
        # attached: the site says "Now watching"
        f"Watcher\t{place}\t1\t1000\t\t",
        # a refused line keeps the held view and says why
        f"Watcher\t{place}\t1\t1000\t\tthe target is not in the world",
        # the target left the map: not attached, nothing named
        "Watcher\t\t\t\t\t0\t0\t0\tNULL\tAlpha is leaving the map\t",
        # attached again, with a fresh clock
        f"Watcher\t{place}\t1\t2000\tAlpha is leaving the map\t",
        # the next process starts with no view
        "Watcher\t\t\t\t\t0\t0\t0\tNULL\tthe worldserver restarted\t",
    ]
    assert observed.splitlines() == expected, observed
    print("PASS the watch state row reads attached, refused, detached and reset")


if __name__ == "__main__":
    replay(sys.argv[1])
