"""Apply the raid credit schema and real writer SQL to the CI MySQL service."""

import json
import os
import subprocess
import sys
from pathlib import Path

MIGRATION = (
    Path(__file__).resolve().parents[1]
    / "data/sql/characters/base/2026_11_29_00_overseer_raid_first_clear_evidence.sql"
)


def replay(emitter: str) -> None:
    def insert(map_id: int, boss: int, guild: int) -> str:
        statement = subprocess.check_output(
            [emitter, str(map_id), str(boss), str(guild)], text=True, timeout=30
        )
        return statement + ";"

    migration = MIGRATION.read_text(encoding="ascii")
    script = "\n".join(
        [
            "DROP DATABASE IF EXISTS overseer_replay_raid_credit;",
            "CREATE DATABASE overseer_replay_raid_credit; USE overseer_replay_raid_credit;",
            "CREATE TABLE guild (guildid INT UNSIGNED PRIMARY KEY, name VARCHAR(24));",
            "INSERT INTO guild VALUES (17, 'First Guild'), (29, 'Other Guild');",
            migration,
            migration,
            "SET timestamp=1700000000;",
            insert(409, 11502, 17),
            "UPDATE guild SET name='Renamed Guild' WHERE guildid=17; SET timestamp=1700003600;",
            insert(409, 11502, 17),
            insert(409, 11502, 29),
            insert(469, 11583, 17),
            insert(531, 15727, 17),
            insert(409, 11502, 100),
            (
                "SELECT raid_keyword, guild_id, guild_name, boss_entry, "
                "UNIX_TIMESTAMP(recorded_at) FROM overseer_raid_first_clear_evidence "
                "ORDER BY raid_keyword, guild_id;"
            ),
            "DROP DATABASE overseer_replay_raid_credit;",
        ]
    )
    mysql = json.loads(
        os.environ.get(
            "MYSQL_REPLAY_COMMAND",
            '["mysql","--protocol=TCP","--host=127.0.0.1","--user=root"]',
        )
    )
    observed = subprocess.check_output(
        [*mysql, "--batch", "--skip-column-names"], input=script, text=True, timeout=60
    )
    expected = [
        "aq\t17\tRenamed Guild\t15727\t1700003600",
        "blackwinglair\t17\tRenamed Guild\t11583\t1700003600",
        "moltencore\t17\tFirst Guild\t11502\t1700000000",
        "moltencore\t29\tOther Guild\t11502\t1700003600",
    ]
    assert observed.splitlines() == expected, observed
    print("PASS stored first raid credit survives duplicate evidence and guild rename")


if __name__ == "__main__":
    replay(sys.argv[1])
