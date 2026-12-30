"""Replay the adapter's own way out of a form that refuses a spell."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from replay_run_family import function

ROOT = Path(__file__).resolve().parents[1]
source = Path(os.environ.get("OVERSEER_REPLAY_SOURCE", ROOT / "src/mod_overseer.cpp")).read_text()
bodies = "\n\n".join(
    function(source, signature)
    for signature in ("static bool FormRefuses(", "static bool LeaveFormFor(")
)
harness = (ROOT / "tests/fixtures/cast_form/replay.cpp").read_text().replace("// ADAPTER", bodies)
with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / "replay.cpp"
    binary = Path(directory) / "replay"
    cpp.write_text(harness)
    compiler = shutil.which(os.environ.get("CXX", "c++"))
    subprocess.run(
        [compiler, "-std=c++17", "-Wall", "-Wextra", str(cpp), "-o", str(binary)],
        check=True, timeout=60,
    )
    subprocess.run([str(binary)], check=True, timeout=5)
print("PASS a form that refuses a spell is left before the cast")
