#!/usr/bin/env python3
"""Partition the pure-decision C++ tests into equal-length shards.

The test list is read from the tests folder at run time, never stored here:
every tests/test_*.cpp file plus the legacy tests/WindowContaminationTest.cpp
is eligible. Weights come from measured wall seconds in the most recent green
main run (scripts/decisions_shard_costs.json); a test missing from the table,
such as one added by a new pull request, still gets a shard with the median
weight so nothing is dropped.

The partition is greedy longest-processing-time: heaviest tests first, each to
the currently lightest shard. A shard that would receive no test is refused,
so a wrong count or an empty folder is red rather than a silent pass.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys

DEFAULT_WEIGHT = 0.812
LEGACY_TEST = "WindowContaminationTest.cpp"


def discover_tests(tests_dir: Path) -> list[str]:
    """Every test the decisions compile loop runs, read from the folder now."""
    if not tests_dir.is_dir():
        raise ValueError(f"tests folder not found: {tests_dir}")
    names = sorted(path.name for path in tests_dir.glob("test_*.cpp"))
    legacy = tests_dir / LEGACY_TEST
    if legacy.is_file():
        names.append(LEGACY_TEST)
    return names


def load_costs(path: Path | None) -> dict[str, float]:
    costs: dict[str, float] = {}
    if path is None:
        return costs
    if not path.is_file():
        raise ValueError(f"costs file not found: {path}")
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        raise ValueError(f"bad JSON in {path}: {exc}") from exc
    if not isinstance(data, dict):
        raise ValueError(f"{path} must hold an object of test name to seconds")
    for name, raw in data.items():
        try:
            costs[str(name)] = float(raw)
        except (TypeError, ValueError) as exc:
            raise ValueError(f"bad seconds for {name!r} in {path}: {raw!r}") from exc
    return costs


def plan(names: list[str], count: int, costs: dict[str, float] | None = None) -> tuple[list[list[str]], list[float]]:
    """Return shard test names and weights; every test lands in exactly one shard."""
    if count < 1:
        raise ValueError("shard count must be at least 1")
    if len(names) < count:
        raise ValueError(f"cannot fill {count} shards from {len(names)} tests; some shard would be empty")
    weights = costs or {}
    ordered = sorted(names, key=lambda name: (-weights.get(name, DEFAULT_WEIGHT), name))
    shards: list[list[str]] = [[] for _ in range(count)]
    loads = [0.0 for _ in range(count)]
    for name in ordered:
        index = min(range(count), key=lambda i: (loads[i], i))
        shards[index].append(name)
        loads[index] += weights.get(name, DEFAULT_WEIGHT)
    if any(not shard for shard in shards):
        raise ValueError("a shard would have no test")
    for shard in shards:
        shard.sort()
    return shards, loads


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tests-dir", default="tests", type=Path)
    parser.add_argument("--shard", required=True, type=int, help="1-based shard number")
    parser.add_argument("--count", required=True, type=int, help="number of shards")
    parser.add_argument(
        "--costs",
        default=Path(__file__).resolve().parent / "decisions_shard_costs.json",
        type=Path,
    )
    args = parser.parse_args(argv)
    if args.count < 1 or args.shard < 1 or args.shard > args.count:
        print(f"bad shard {args.shard} of {args.count}", file=sys.stderr)
        return 2
    try:
        names = discover_tests(args.tests_dir)
        costs = load_costs(args.costs)
        shards, _loads = plan(names, args.count, costs)
    except ValueError as exc:
        print(f"decisions shards: {exc}", file=sys.stderr)
        return 1
    chosen = shards[args.shard - 1]
    if not chosen:
        print(f"decisions shard {args.shard}/{args.count} has no test", file=sys.stderr)
        return 1
    for name in chosen:
        print(args.tests_dir / name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
