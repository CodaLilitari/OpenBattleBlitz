"""Data-free checks for the two Versus regression formats."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import compare_versus as check


def matrix():
    return [f"{i} {j} {6 + (i + 2*j) % 5} 7 140 2 2 138 1 2 0 8 9 50 550"
            for i in range(1, 15) for j in range(1, 15)]


def trace(*, hit=138, hp=950):
    rows = []
    chain = 2166136261
    for n in range(1, 141):
        mask = 64 if n == 126 else 0
        health = hp if n >= hit else 1000
        rows.append(f"tick {n} {mask} {mask} {1 if n < 139 else 2} {2 if n < 140 else 3} 1000 {health} {n}")
        chain = ((chain ^ n) * 16777619) & 0xffffffff
    return rows + [f"12 13 9 139 140 2 139 {hit} 1 2 0 140 {chain} 10 570"]


class Results(unittest.TestCase):
    def test_full_and_per_seat(self):
        for rows in (matrix(), matrix()[42:56]):
            result = check.compare(rows, rows)
            self.assertTrue(result["passed"])
            self.assertEqual(result["matches"], len(rows))
            self.assertIsNone(result["firstDifference"])

    def test_reject_incomplete_even_when_both_identical(self):
        full, game = matrix(), trace()
        for bad in ([], full[:1], full[:-1], full[1:15], full[:195] + [full[0]],
                    game[:-1], game[:50] + game[51:], game[:4] + game[3:],
                    game + [game[-1]], ["tick xyz"] + game[1:]):
            with self.subTest(length=len(bad)), self.assertRaises(ValueError):
                check.compare(bad, bad)

    def test_summary_does_not_guess_diverging_tick(self):
        a, b = matrix(), matrix()
        b[41] = b[41].replace(" 8 9 ", " 8 10 ")
        delta = check.compare(a, b)["firstDifference"]
        self.assertEqual(delta["pair"], [3, 14])
        self.assertEqual(delta["field"], "chain")
        self.assertIsNone(delta["tick"])

    def test_first_gameplay_change(self):
        a, b = trace(), trace(hit=137, hp=960)
        result = check.compare(a, b)
        self.assertFalse(result["passed"])
        self.assertEqual(result["firstDifference"],
                         dict(pair=[12, 13], tick=137, field="hp2", reference=1000, actual=960))

    def test_reject_inconsistent_claims(self):
        for index, value in [(0, 0), (2, 7), (3, 8), (4, 139), (5, 3), (6, 0), (7, 1),
                             (8, 2), (9, 0), (10, 3), (11, 99), (12, 123), (13, -1), (14, 600)]:
            rows = trace()
            fields = rows[-1].split()
            fields[index] = str(value)
            rows[-1] = " ".join(fields)
            with self.subTest(index=index), self.assertRaises(ValueError):
                check.compare(rows, rows)

    def test_impossible_tick_rows(self):
        for tick, field, value in [(1, 4, 2), (2, 4, 4), (139, 4, 1), (140, 4, 1),
                                   (140, 5, 0), (140, 5, 6), (14, 2, 128), (15, 7, 1001),
                                   (16, 8, 2**32)]:
            rows = trace()
            fields = rows[tick - 1].split()
            fields[field] = str(value)
            rows[tick - 1] = " ".join(fields)
            with self.subTest(tick=tick, field=field), self.assertRaises(ValueError):
                check.compare(rows, rows)

    def test_cli_status_and_line_endings(self):
        with tempfile.TemporaryDirectory() as tmp:
            left, right = Path(tmp)/"linux", Path(tmp)/"win"
            left.write_bytes("\n".join(trace()).encode("ascii"))
            for status, rows in [(0, trace()), (1, trace(hp=975)), (2, trace()[:-1])]:
                right.write_bytes(("\r\n".join(rows) + "\r\n").encode("ascii"))
                run = subprocess.run([sys.executable, "-B", check.__file__, left, right],
                                     capture_output=True, timeout=12)
                self.assertEqual(run.returncode, status, run.stderr)
                self.assertEqual(json.loads(run.stdout)["passed"], status == 0)


if __name__ == "__main__":
    unittest.main()
