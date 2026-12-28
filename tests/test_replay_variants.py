"""Exercise the four input edits and their file guards without any game data."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import make_replay_variants as recipes


class Variants(unittest.TestCase):
    def test_manifest_has_all_four_complete_recordings(self):
        base = json.loads((recipes.TESTS / "replays.json").read_bytes())
        extra = json.loads((recipes.TESTS / "replay_variants.json").read_bytes())
        for field in ("source", "revision", "schema", "archiveSha1", "contentSha1"):
            self.assertEqual(extra[field], base[field])
        cases = extra["cases"]
        self.assertEqual({n: m["sourceCase"] for n, m in cases.items()}, recipes.PARENTS)
        self.assertTrue(cases.keys().isdisjoint(base["cases"]))
        self.assertEqual(sum(c["ticks"] for c in cases.values()), 13078)
        for case in cases.values():
            self.assertEqual(case["ticks"], base["cases"][case["sourceCase"]]["ticks"])
            self.assertEqual(case["checks"][-1]["tick"], case["ticks"])
            for key in ("sha256", "projectorStateSha256", "projectorFramesSha256"):
                self.assertRegex(case[key], r"^[0-9a-f]{64}$")

    def test_seed_only(self):
        for name, seed in (("robin_alt_seed", 20261226), ("chain_alt_seed", 37)):
            events = [dict(tick=7, type="move", x=16, y=21)]
            source = json.dumps(dict(name="base", seed=1, ticks=10, events=events)).encode()
            data = recipes.transform(source, name, seed)
            self.assertEqual(json.loads(data), dict(name=name, seed=seed, ticks=10, events=events))
            self.assertTrue(data.endswith(b"\n"))
            self.assertNotIn(b"\r", data)

    def test_resume(self):
        click = [dict(tick=t, type=k, x=300, y=49)
                 for t, k in ((1280, "move"), (1282, "down"), (1284, "up"))]
        src = json.dumps({"events": [dict(tick=5, type="up"), *click, dict(tick=1600, type="down")]})
        row = json.loads(recipes.transform(src.encode(), "pause_by_key", 12345))
        self.assertEqual(row["events"], [
            dict(tick=5, type="up"), dict(tick=1282, type="key", key="KeyP", down=True, subMs=5),
            dict(tick=1284, type="key", key="KeyP", down=False, subMs=5), dict(tick=1600, type="down")])

    def test_taps(self):
        events = [dict(tick=5, type="move"), dict(tick=10, type="key", key="KeyZ", down=True, subMs=5),
                  dict(tick=11, type="key", key="KeyZ", down=False, subMs=5)]
        raw = json.dumps(dict(events=events)).encode()
        out = json.loads(recipes.transform(raw, "short_taps", 12345))
        self.assertEqual(out["events"], [events[0], dict(events[1], subMs=3), dict(events[2], tick=10, subMs=24)])

    def test_reject_changed_bytes_before_writing(self):
        with tempfile.TemporaryDirectory() as folder:
            inputs = Path(folder)
            target = inputs / "generated"
            raw = b'{"events":[]}'
            base, cases = {}, {}
            for name, parent in recipes.PARENTS.items():
                (inputs / (parent + ".json")).write_bytes(raw)
                base[parent] = {"sha256": hashlib.sha256(raw).hexdigest()}
                data = recipes.transform(raw, name, 1)
                cases[name] = {"seed": 1, "sha256": hashlib.sha256(data).hexdigest()}
            with self.assertRaisesRegex(ValueError, "input"):
                recipes.generate(inputs, target, base, dict(cases, short_taps=dict(seed=1, sha256="")))
            self.assertFalse(target.exists())
            recipes.generate(inputs, target, base, cases)
            self.assertEqual(len(list(target.iterdir())), 4)
            with self.assertRaises(FileExistsError):
                recipes.generate(inputs, target, base, cases)
            (inputs / "menus_misc.json").write_bytes(raw + b"\n")
            with self.assertRaisesRegex(ValueError, "menus_misc"):
                recipes.generate(inputs, inputs / "again", base, cases)
            self.assertFalse((inputs / "again").exists())


if __name__ == "__main__":
    unittest.main()
