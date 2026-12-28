#!/usr/bin/env python3
"""Check project metadata, the README gallery and synthetic trace fixtures."""
import copy
import json
import struct
import subprocess
import sys
import tempfile
import unittest
from html.parser import HTMLParser
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import verify_replay as v


def tick(index):
    actor = dict(x=1.5, y=2, health=10, currMove=2, state=0, dir=1, moveState=None,
                 nextMove=0, nextMoveArg=0)
    return dict(tick=index, frame=11, ms=index * 33, rngState=0xffffffff, screen=5,
                playerID=1, enemyID=6, victories=0, paused=0, unlockedPlayers="1111111111",
                unlockedEnemies="1000010000", defeatedEnemies="0000000000", fbHash="a" * 16,
                fight=dict(roundNum=1, roundState=1, clock=25, playerWins=0, enemyWins=0,
                           player=actor, enemy=actor.copy()))


def trace():
    return dict(schema=1, side=v.NATIVE, scenario="fixture", scenarioSha1="b" * 40, seed=17,
                inputSha1="c" * 40, archiveSha1=v.REFERENCE_ARCHIVE, contentSha1=v.REFERENCE_CONTENT,
                referenceData=True, tickCount=3, eventCount=2, mode="BYTECODE-VM",
                coverage=dict(expected=1812, registered=0, matched=0),
                dispatch=dict(static=0, bytecode=10), ticks=[tick(i) for i in (1, 2, 3)])


def expectation():
    return dict(scenarioSha1="b" * 40, inputSha1="c" * 40, seed=17, ticks=3, events=2, checks=[
        {"tick": 2, "fight.enemy.health": 10, "fight.enemy.moveState": None},
        {"tick": 3, "inFight": True, "screen": 5, "enemyID": 6, "defeatedEnemies": "0000000000"}])


class ProjectMetadataTest(unittest.TestCase):
    def test_tracker_identifies_the_reference_archive(self):
        root = Path(__file__).resolve().parents[1]
        tracker = json.loads((root / ".recomp.json").read_bytes())
        manifest = json.loads((root / "tests/replays.json").read_bytes())
        for key in ("game", "system", "type", "project"):
            self.assertTrue(tracker.get(key), key)
        self.assertEqual(tracker["original"]["sha1"], manifest["archiveSha1"])

    def test_readme_gallery(self):
        root = Path(__file__).resolve().parents[1]
        images = {}

        class Gallery(HTMLParser):
            def handle_starttag(self, tag, attrs):
                attrs = dict(attrs)
                if tag == "img" and attrs.get("src", "").startswith("docs/screenshots/"):
                    images[attrs["src"]] = attrs.get("alt", "")

        Gallery().feed((root / "README.md").read_text(encoding="utf-8"))
        files = {p.relative_to(root).as_posix() for p in (root / "docs/screenshots").glob("*.png")}
        dimensions = {
            "title.png": (600, 400),
            "selection.png": (600, 400),
            "robin-vs-jinx.png": (600, 400),
            "raven-summon.png": (600, 400),
            "setup.png": (800, 552),
            "quick-settings.png": (1280, 720),
            "android-setup.png": (1280, 720),
            "robin-vs-jinx-hd.png": (1200, 800),
            "versus-menu.png": (600, 400),
            "versus-roster.png": (1200, 800),
            "versus-powers.png": (1200, 800),
            "versus-crossover.png": (1200, 800),
            "versus-slade.png": (1200, 800),
            "versus-red-x.png": (1200, 800),
            "android-versus.png": (1280, 720),
        }
        self.assertEqual(files, {"docs/screenshots/" + name for name in dimensions})
        self.assertEqual(set(images), files)
        guide = (root / "docs/verification.md").read_text(encoding="utf-8")
        for path, alt in images.items():
            with self.subTest(image=path):
                self.assertTrue(alt.strip())
                self.assertIn(path.removeprefix("docs/"), guide)
                with (root / path).open("rb") as f:
                    header = f.read(24)
                self.assertEqual(header[:8], b"\x89PNG\r\n\x1a\n")
                self.assertEqual(header[12:16], b"IHDR")
                self.assertEqual(struct.unpack(">II", header[16:]), dimensions[Path(path).name])


class VerifierTest(unittest.TestCase):
    def setUp(self):
        self.actual, self.ref = trace(), trace()
        self.ref.update(side=v.SECONDARY, revision="d" * 40)
        self.spec = expectation()

    def test_transient_change_reconverges_without_changing_hashes(self):
        self.actual["ticks"][1]["fight"]["enemy"]["health"] = 0
        result = v.verify(self.actual, self.ref, self.spec)
        self.assertFalse(result["passed"])
        self.assertEqual(result["firstDifference"], dict(tick=2, field="fight.enemy.health",
                                                        expected=10, actual=0))
        self.assertEqual(result["stateMismatchTicks"], 1)
        self.assertEqual(result["frameMismatchTicks"], 0)
        self.assertEqual(result["failedCheckpoints"], 1)

    def test_unchanged_fight_and_clock_are_insufficient(self):
        for key, bad in (("screen", 3), ("enemyID", 7), ("defeatedEnemies", "0000010000")):
            with self.subTest(key=key):
                actual = trace()
                actual["ticks"][-1][key] = bad
                row = v.verify(actual, spec=self.spec)
                self.assertFalse(row["passed"])
                self.assertEqual(row["firstOutcome"]["field"], key)

    def test_missing_fight_and_missing_null_are_distinct(self):
        del self.actual["ticks"][1]["fight"]
        self.assertEqual(v.verify(self.actual, self.ref)["firstState"]["field"], "inFight")
        self.assertFalse(v.verify(self.actual, spec=self.spec)["passed"])
        del self.actual["ticks"][0]["fight"]["enemy"]["moveState"]
        with self.assertRaisesRegex(ValueError, "tick 1"):
            v.verify(self.actual, self.ref)

    def test_can_report_pixels_without_failing_state(self):
        self.ref["ticks"][0]["fbHash"] = "0" * 16
        strict = v.verify(self.actual, self.ref)
        state = v.verify(self.actual, self.ref, state_only=True)
        self.assertFalse(strict["passed"])
        self.assertTrue(state["passed"])
        self.assertEqual(state["firstFrame"], strict["firstDifference"])
        self.assertEqual(state["frameMismatchTicks"], 1)
        self.ref["ticks"][2]["paused"] = 1
        self.assertEqual(v.verify(self.actual, self.ref)["firstDifference"]["tick"], 1)
        self.assertEqual(v.verify(self.actual, self.ref, state_only=True)["firstDifference"]["tick"], 3)

    def test_signed_rng_and_limited_projector_scope(self):
        original = dict(side=v.ORIGINAL, scenario="fixture", seed=17,
                        ticks=[dict(tick=i, frame=11, ms=33*i, rngState=-1) for i in (1, 2, 3)])
        row = v.verify(self.actual, original)
        self.assertTrue(row["passed"])
        self.assertEqual(row["scope"], ["frame", "ms", "rngState"])
        self.assertIsNone(row["frameMismatchTicks"])
        self.assertFalse(row["inputDigestAvailable"])
        original["ticks"][1]["rngState"] = 0
        self.assertEqual(v.verify(self.actual, original)["firstDifference"]["field"], "rngState")
        original["scenarioSha1"] = "f" * 40
        with self.assertRaisesRegex(ValueError, "scenario files"):
            v.verify(self.actual, original)

    def test_projector_hashes_are_optional_but_complete_and_strict(self):
        original = dict(side=v.ORIGINAL, scenario="fixture", seed=17, complete=True,
                        ticks=[dict(tick=i, frame=11, ms=33*i, rngState=-1, fbHash="a"*16) for i in (1, 2, 3)])
        row = v.verify(self.actual, original)
        self.assertTrue(row["passed"])
        self.assertEqual(row["frameMismatchTicks"], 0)
        self.assertIn("fbHash", row["scope"])
        original["ticks"][1]["fbHash"] = "b" * 16
        row = v.verify(self.actual, original)
        self.assertEqual(row["firstDifference"]["tick"], 2)
        self.assertEqual(row["frameMismatchTicks"], 1)
        self.assertTrue(v.verify(self.actual, original, state_only=True)["passed"])
        with self.assertRaisesRegex(ValueError, "incomplete Projector"):
            v.verify(self.actual, dict(original, complete=False))
        del original["ticks"][1]["fbHash"]
        with self.assertRaisesRegex(ValueError, "partial Projector"):
            v.verify(self.actual, original)

    def test_direct_rgb_is_checked_independently(self):
        pixels = dict(frames=3, pixels=720000, differentFrames=0, differentPixels=0, first=None)
        self.actual["frameComparison"] = pixels
        self.assertTrue(v.verify(self.actual, self.ref)["passed"])
        pixels.update(differentFrames=1, differentPixels=1,
                      first=dict(tick=2, x=1, y=0, expected=0xff0000, actual=0xfe0000))
        row = v.verify(self.actual, self.ref)
        self.assertEqual(row["firstDifference"], dict(field="rgb", **pixels["first"]))
        self.assertFalse(row["passed"])
        self.assertEqual(row["frameMismatchTicks"], 0)
        self.assertTrue(v.verify(self.actual, self.ref, state_only=True)["passed"])
        pixels["first"]["x"] = 600
        with self.assertRaisesRegex(ValueError, "RGB"):
            v.verify(self.actual, self.ref)
        pixels["first"]["x"] = 1
        pixels["frames"] = 2
        with self.assertRaisesRegex(ValueError, "incomplete RGB"):
            v.verify(self.actual, self.ref)

    def test_projector_digests_catch_a_recovered_tick_between_checkpoints(self):
        spec = dict(self.spec, **v.projector_digests(self.actual["ticks"]))
        self.assertTrue(v.verify(self.actual, spec=spec)["passed"])
        self.actual["ticks"][0]["rngState"] = -1  # equivalent signed form
        self.assertTrue(v.verify(self.actual, spec=spec)["passed"])
        self.actual["ticks"][0]["ms"] -= 1
        row = v.verify(self.actual, spec=spec)
        self.assertFalse(row["passed"])
        self.assertEqual(row["failedCheckpoints"], 0)
        self.assertEqual(row["firstDifference"]["field"], "projectorStateSha256")
        self.assertIsNone(row["firstDifference"]["tick"])
        self.assertEqual(v.verify(self.actual, self.ref, spec)["firstDifference"]["tick"], 1)
        self.assertFalse(v.verify(self.actual, spec=spec, state_only=True)["passed"])

    def test_projector_frame_digest_respects_state_only(self):
        spec = dict(self.spec, **v.projector_digests(self.actual["ticks"]))
        self.actual["ticks"][0]["fbHash"] = "f" * 16
        row = v.verify(self.actual, spec=spec)
        self.assertFalse(row["passed"])
        self.assertEqual(row["firstDifference"]["field"], "projectorFramesSha256")
        self.assertTrue(v.verify(self.actual, spec=spec, state_only=True)["passed"])
        del spec["projectorFramesSha256"]
        with self.assertRaisesRegex(ValueError, "digests"):
            v.verify(self.actual, spec=spec)

    def test_cannot_skip_align_or_reorder(self):
        for i in (1, 3, None, 2.0, True):
            self.ref["ticks"][1]["tick"] = i
            with self.assertRaisesRegex(ValueError, "tick 2"):
                v.verify(self.actual, self.ref)
        with self.assertRaisesRegex(ValueError, "different durations"):
            v.verify(self.actual, dict(self.ref, ticks=self.ref["ticks"][:1]))

    def test_refuses_missing_data_and_wrong_recordings(self):
        for key, bad in (("health", None), ("x", float("nan")), ("y", True)):
            data = trace()
            data["ticks"][-1]["fight"]["player"][key] = bad
            with self.assertRaisesRegex(ValueError, "tick 3"):
                v.verify(data, self.ref)
        for key, bad in (("tickCount", 2), ("seed", 1), ("scenarioSha1", "0"*40),
                         ("inputSha1", "0"*40), ("eventCount", 0), ("contentSha1", "0"*40)):
            with self.subTest(key=key), self.assertRaises(ValueError):
                v.verify({**self.actual, key: bad}, spec=self.spec)
        with self.assertRaisesRegex(ValueError, "inputSha1"):
            v.verify(self.actual, dict(trace(), inputSha1="0" * 40))

    def test_repacked_files_match_by_content(self):
        self.actual["archiveSha1"] = ""
        self.assertTrue(v.verify(self.actual, self.ref, self.spec)["passed"])
        self.actual.update(referenceData=False, contentSha1="e" * 40)
        with self.assertRaisesRegex(ValueError, "different game data"):
            v.verify(self.actual, self.ref)
        with self.assertRaisesRegex(ValueError, "reference game files"):
            v.verify(self.actual, spec=self.spec)

    def test_static_coverage_and_execution_are_both_required(self):
        self.actual.update(mode="STATIC-RECOMP", coverage=dict(expected=3, registered=3, matched=3),
                           dispatch=dict(static=10, bytecode=0))
        self.assertTrue(v.verify(self.actual, self.ref)["passed"])
        for section, key, value in (("dispatch", "bytecode", 1), ("dispatch", "static", 0),
                                    ("coverage", "matched", 2), ("coverage", "registered", 4)):
            data = copy.deepcopy(self.actual)
            data[section][key] = value
            with self.subTest(key=key), self.assertRaises(ValueError):
                v.verify(data, self.ref)
        with self.assertRaisesRegex(ValueError, "mixed"):
            v.verify(dict(self.actual, mode="MIXED"), self.ref)

    def test_no_vacuous_pass(self):
        with self.assertRaises(ValueError):
            v.verify(self.actual)
        for checks in ([], self.spec["checks"][:-1], self.spec["checks"][::-1], [{"tick": 3}]):
            with self.assertRaises(ValueError):
                v.verify(self.actual, spec=dict(self.spec, checks=checks))

    def test_cli_exit_status_and_strict_json(self):
        with tempfile.TemporaryDirectory() as d:
            a, b = Path(d) / "actual.json", Path(d) / "ref.json"
            a.write_text(json.dumps(self.actual))
            for expected, body in [(0, json.dumps(self.ref)), (1, json.dumps(self.ref).replace('"health": 10', '"health": 9')),
                                   (2, '{"tick":1,"tick":1}'), (2, '{"bad":NaN}'), (2, '{"ticks":[')]:
                b.write_text(body)
                result = subprocess.run([sys.executable, "-B", v.__file__, a, "--against", b],
                                        capture_output=True, timeout=15)
                self.assertEqual(result.returncode, expected, result.stderr)
                self.assertEqual(json.loads(result.stdout)["passed"], expected == 0)


if __name__ == "__main__":
    unittest.main()
