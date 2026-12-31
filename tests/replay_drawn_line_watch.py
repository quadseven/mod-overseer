"""Run the drawn-line watch of patch 0036 as it stands in the patch.

The watch is one function template in a header of its own, so the header is cut
out of the patch and compiled against stand-ins for the bot and its spline. What
is asserted: which moves it reports, how often, and that it asks for no path and
starts no move. No realm or network is used.
"""

import re
import subprocess
import tempfile
import unittest
from pathlib import Path

PATCHES = Path(__file__).resolve().parent.parent / "patches/mod-playerbots"
PATCH = PATCHES / "0036-a-long-move-without-a-path-names-its-mover.patch"

HARNESS = r"""
#include <cmath>
#include <cstdint>
#include <iostream>
#include "DrawnLineWatch.h"

struct Point { float x, y, z; };
struct Spline {
    bool finalized = false, falling = false;
    int index = 1;
    Point points[4] = {{0, 0, 0}, {0, 0, 0}, {0, 605, 46}, {0, 610, 46}};
    bool Finalized() const { return finalized; }
    bool isFalling() const { return falling; }
    int _currentSplineIdx() const { return index; }
    Spline const& _Spline() const { return *this; }
    int first() const { return 0; }
    int end = 3;
    int last() const { return end; }
    mutable bool outside = false;
    Point getPoint(int i) const
    {
        outside = outside || i < first() || i > last();
        return points[i < 0 ? 0 : i > 3 ? 3 : i];
    }
};

int failures = 0;
void Check(bool held, char const* what)
{
    std::cout << (held ? "ok   " : "FAIL ") << what << "\n";
    failures += !held;
}

int main()
{
    using namespace DrawnLineWatch;
    constexpr uint32_t MINUTE = 60 * 1000;
    Spline s;
    uint32_t last = 0;
    std::optional<float> yards = LongLeg(s, false, 5 * MINUTE, last);
    Check(yards && *yards > 606 && *yards < 607, "a 607-yard leg is reported with its length");
    Check(last == 5 * MINUTE, "and the time is kept");
    Check(!LongLeg(s, false, 14 * MINUTE, last), "the same bot is quiet for ten minutes");
    Check(LongLeg(s, false, 15 * MINUTE, last).has_value(), "and may speak again after them");

    last = 0;
    Check(LongLeg(s, false, 1000, last).has_value(), "the first line needs no ten minutes of uptime");
    last = UINT32_MAX - MINUTE;
    Check(!LongLeg(s, false, 5 * MINUTE, last), "a clock that wraps does not shorten the wait");

    last = 0;
    Check(!LongLeg(s, true, MINUTE, last), "a taxi, a ship and a vehicle carry the bot, which is no such move");
    s.falling = true;
    Check(!LongLeg(s, false, MINUTE, last), "nor is a fall");
    s.falling = false;
    s.finalized = true;
    Check(!LongLeg(s, false, MINUTE, last), "nor a bot that stands");
    s.finalized = false;
    s.index = 2;
    Check(!LongLeg(s, false, MINUTE, last), "a short leg of a path is quiet");
    s.index = 1;
    s.points[2] = {0, 100, 0};
    Check(!LongLeg(s, false, MINUTE, last), "100 yards are still quiet");
    for (int index : {-1, 3, 4})
    {
        s.index = index;
        Check(!LongLeg(s, false, MINUTE, last) && !s.outside, "a leg outside the spline is never read");
    }
    s.index = s.end = 0;
    s.points[1] = {0, 900, 0};
    Check(!LongLeg(s, false, MINUTE, last) && !s.outside, "nor is the leg a one-point spline does not have");
    s.end = 3;
    s.index = 2;
    s.points[3] = {0, 900, 0};
    Check(LongLeg(s, false, MINUTE, last).has_value() && !s.outside, "the last leg is still seen");
    last = 0;
    s.points[3] = {0, 110, 0};
    Check(!LongLeg(s, false, MINUTE, last) && last == 0, "a quiet look keeps no time");
    return failures ? 1 : 0;
}
"""


def new_file(patch, path):
    """The text of a file the patch adds."""
    part = patch.split(f"+++ b/{path}\n", 1)[1].split("\ndiff --git ", 1)[0]
    return "\n".join(line[1:] for line in part.splitlines() if line.startswith("+")) + "\n"


class DrawnLineWatch(unittest.TestCase):
    def setUp(self):
        self.patch = PATCH.read_text(encoding="utf-8")
        self.header = new_file(self.patch, "src/Bot/DrawnLineWatch.h")
        self.body = self.patch.split("\ndiff --git ", 1)[1]

    def test_the_watch_reports_what_it_should_and_no_more(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "DrawnLineWatch.h").write_text(self.header, encoding="utf-8")
            (Path(tmp) / "main.cpp").write_text(HARNESS, encoding="utf-8")
            cmd = ["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "main.cpp", "-o", "watch"]
            built = subprocess.run(cmd, cwd=tmp, capture_output=True, text=True, timeout=100)
            self.assertEqual(built.returncode, 0, built.stderr[-3000:])
            ran = subprocess.run(["./watch"], cwd=tmp, capture_output=True, text=True, timeout=20)
        self.assertEqual(ran.returncode, 0, ran.stdout)

    def added(self):
        return "\n".join(
            line[1:] for line in self.body.splitlines() if line.startswith("+") and not line.startswith("+++")
        )

    def test_it_searches_no_path_and_starts_no_move(self):
        for word in ("PathGenerator", "CalculatePath", "MovePoint", "MoveTo(", "->Clear(", "StopMoving", "Set("):
            self.assertNotIn(word, self.added())

    def test_it_changes_no_line_of_the_module(self):
        removed = [x for x in self.body.splitlines() if re.match(r"-(?!-- )", x)]
        self.assertEqual(removed, [])

    def test_the_line_names_the_mover(self):
        for word in ("mover", "action", "last aim", "swims", "flies", "group"):
            self.assertRegex(self.added(), rf'"[^"]*\b{word}\b[^"]*"')


if __name__ == "__main__":
    unittest.main()
