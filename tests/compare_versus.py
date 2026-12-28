#!/usr/bin/env python3
"""Compare two bb_versus_tests --matches or --trace-pair reports, in JSON.

These tests measure consistency between builds. Original campaign recordings
have a separate format and use tools/verify_replay.py.
"""
import argparse
import json
from pathlib import Path

COUNT = 14
MATCH = ("p1", "p2", "arena", "opening", "ticks", "rounds", "active", "firstHit",
         "winner", "wins1", "wins2", "final", "chain", "minX", "maxX")
TICK = ("tick", "buttons1", "buttons2", "round", "phase", "hp1", "hp2", "state")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def numbers(fields, keys, line):
    require(len(fields) == len(keys) and all(x.isascii() and x.isdecimal() and len(x) <= 10
                                              for x in fields), f"Invalid row at line {line}")
    row = [int(x) for x in fields]
    require(max(row) < 2**32, f"Integer too large at line {line}")
    return row


def parse(lines):
    require(lines, "Empty report")
    ticks = []
    if lines[0].startswith("tick "):
        require(140 <= len(lines) <= 12501, "Expected ticks and one result")
        for n, line in enumerate(lines[:-1], 1):
            fields = line.split()
            require(fields[:1] == ["tick"], f"Missing tick {n}")
            row = numbers(fields[1:], TICK, n)
            previous = ticks[-1][3] if ticks else 0
            require(row[0] == n and max(row[1:3]) <= 127 and 1 <= row[4] <= 5 and
                    max(1, previous) <= row[3] <= previous + 1 and max(row[5:7]) <= 1000,
                    f"Invalid tick {n}")
            ticks.append(row)
        lines = lines[-1:]
    else:
        require(len(lines) in (COUNT, COUNT**2), "Expected one complete seat or the full matrix")
    pairs = []
    for n, line in enumerate(lines):
        row = numbers(line.split(), MATCH, len(ticks) + n + 1)
        i, j, arena, _, duration, rounds, active, hit, winner, a, b, _, _, x0, x1 = row
        require(1 <= i <= COUNT and 1 <= j <= COUNT and arena == 6 + (i + 2*j) % 5,
                f"Invalid pairing at result {n+1}")
        if not ticks:
            seat = n // COUNT + 1 if len(lines) > COUNT else (pairs[0][0] if pairs else i)
            require([i, j] == [seat, n % COUNT + 1], f"Pair out of order at result {n+1}")
        require(139 <= duration <= 12500 and 2 <= rounds <= active <= duration and
                1 <= hit <= duration and 0 <= x0 <= x1 < 600, f"Invalid match for {i} vs {j}")
        require(max(a, b) == 2 and winner == (3 if a == b else 1 if a > b else 2),
                f"Inconsistent score for {i} vs {j}")
        pairs.append(row)
    if ticks:
        active_rows = [t for t in ticks if t[4] == 2]
        contact = next((t[0] for t in active_rows if min(t[5:7]) < 1000), None)
        chain = 2166136261
        for tick in ticks:
            chain = ((chain ^ tick[-1]) * 16777619) & 0xffffffff
        require(len(ticks) == duration and len(active_rows) == active and contact == hit and
                max(t[3] for t in active_rows) == rounds, "Inconsistent match timing")
        require(ticks[138][-1] == row[3] and ticks[-1][-1] == row[11] and chain == row[12],
                "Inconsistent opening, final state or checksum chain")
    return pairs, ticks


def compare(reference, actual):
    left, before = parse(reference)
    right, after = parse(actual)
    require([m[:2] for m in left] == [m[:2] for m in right], "Different pairings")
    result = dict(passed=True, matches=len(left), firstDifference=None,
                  kind="trace" if before else "matches")

    def mismatch(pair, tick, field, expected, got):
        delta = dict(pair=pair, tick=tick, field=field, reference=expected, actual=got)
        return dict(result, passed=False, firstDifference=delta)

    for a, b in zip(before, after):
        for name, x, y in zip(TICK, a, b):
            if x != y:
                return mismatch(left[0][:2], a[0], name, x, y)
    if len(before) != len(after):
        return mismatch(left[0][:2], min(len(before), len(after)) + 1,
                        "ticks", len(before), len(after))
    for a, b in zip(left, right):
        for name, x, y in zip(MATCH, a, b):
            if x != y:
                return mismatch(a[:2], None, name, x, y)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("actual", type=Path)
    args = parser.parse_args()
    try:
        result = compare(args.reference.read_text(encoding="ascii").splitlines(),
                         args.actual.read_text(encoding="ascii").splitlines())
    except (ValueError, OSError) as exc:
        print(json.dumps(dict(passed=False, error=str(exc))))
        return 2
    print(json.dumps(result))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
