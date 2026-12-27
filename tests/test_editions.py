#!/usr/bin/env python3
"""Exercise version comparisons with synthetic file inventories."""
from pathlib import Path
import sys
import tempfile
import zipfile
from unittest.mock import patch
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import inspect_edition as edition
from inspect_edition import compare


def metadata(rows, loaded=None):
    return dict(files=[{"file": name, "sha256": digest} for name, digest in rows], loaded=loaded)


class EditionTest(unittest.TestCase):
    def test_identify_uses_bytes_and_size_without_probe(self):
        with tempfile.TemporaryDirectory() as tmp:
            movie = Path(tmp) / "NotTheTitle.dcr"
            movie.write_bytes(b"abc")
            report = edition.inspect(None, movie)
            item = report["files"][0]
            self.assertNotIn("loaded", report)
            self.assertEqual(item["file_bytes"], 3)
            self.assertEqual(item["cdx_sha1"], "VGMT4NSHA2AWVOR6EVYXQUGCNSONBWE5")
            self.assertIsNone(item["archive_match"])
            with patch.dict(edition.MOVIES, {(3, item["cdx_sha1"]): "test"}):
                package = Path(tmp) / "original.zip"
                with zipfile.ZipFile(package, "w") as z:
                    z.writestr("folder/GAME.DCR", b"abc")
                    z.writestr("player.exe", b"ignore")
                other = edition.inspect(None, package)
                self.assertEqual(other["summary"], {"files": 1})
                self.assertEqual(other["files"][0]["archive_match"], "test")
                self.assertTrue(compare(report, other)["same_director_bytes"])
            with patch.dict(edition.MOVIES, {(4, item["cdx_sha1"]): "wrong-size"}):
                self.assertIsNone(edition.inspect(None, movie)["files"][0]["archive_match"])

    def test_truncated_capture_is_not_a_build(self):
        with tempfile.TemporaryDirectory() as tmp:
            movie = Path(tmp) / "game.dcr"
            movie.write_bytes(b"abc")
            part = "VGMT4NSHA2AWVOR6EVYXQUGCNSONBWE5"
            full = "QH7IX7UHK5WD5SZCIJXY4V4EOOBJC6WP"
            capture = "20071013164905"
            with patch.dict(edition.ENGLISH_FRAGMENTS, {(3, part): capture}, clear=True), \
                    patch.dict(edition.MOVIES, {(4, full): "en"}, clear=True):
                fragment = edition.inspect(None, movie)["files"][0]
                self.assertIsNone(fragment["archive_match"])
                self.assertEqual(fragment["incomplete_capture"], capture)
                movie.write_bytes(b"abcd")
                complete = edition.inspect(None, movie)["files"][0]
                self.assertEqual(complete["archive_match"], "en")
                self.assertNotIn("incomplete_capture", complete)
                self.assertEqual(complete["matching_prefixes"],
                                 [{"capture": capture, "bytes": 3, "cdx_sha1": part}])
                movie.write_bytes(b"abd")
                unknown = edition.inspect(None, movie)["files"][0]
                self.assertNotIn("incomplete_capture", unknown)
                self.assertNotIn("matching_prefixes", unknown)

    def test_rename_repack_and_changed_cast(self):
        a = metadata([("game.dcr", "1"), ("raven.cct", "2"), ("spark.cct", "3")],
                     {"handlers": 10, "select_figures": 5, "content_sha1": "different"})
        b = metadata([("BattleBlitz.dcr", "1"), ("Raven.cct", "9"), ("new.cct", "4")],
                     {"handlers": 15, "select_figures": 5, "content_sha1": "file"})
        delta = compare(a, b)
        self.assertFalse(delta["same_director_bytes"])
        self.assertEqual(delta["renamed"], [["game.dcr", "BattleBlitz.dcr"]])
        self.assertEqual(delta["changed"], [["raven.cct", "Raven.cct"]])
        self.assertEqual(delta["only_first"], ["spark.cct"])
        self.assertEqual(delta["only_second"], ["new.cct"])
        self.assertEqual(delta["count_changes"], {"handlers": [10, 15]})

    def test_duplicate_names_and_duplicate_payloads(self):
        rows = [("game.dcr", "1"), ("game.dcr", "2"), ("empty.cct", "2")]
        a = metadata(rows)
        b = metadata(list(reversed(rows)))
        delta = compare(a, b)
        self.assertTrue(delta["same_director_bytes"])
        self.assertEqual(delta["identical"], 3)
        self.assertIsNone(delta["count_changes"])
        c = metadata([("game.dcr", "2"), ("b.cct", "2")])
        delta = compare(a, c)
        self.assertEqual(delta["identical"], 1)
        self.assertEqual(delta["only_first"], ["game.dcr"])
        self.assertEqual(delta["renamed"], [["empty.cct", "b.cct"]])
        self.assertFalse(delta["same_director_bytes"])

    def test_identical_content_with_different_names(self):
        delta = compare(metadata([("a.dcr", "1")]), metadata([("b.dcr", "1")]))
        self.assertTrue(delta["same_director_bytes"])
        self.assertEqual(delta["renamed"], [["a.dcr", "b.dcr"]])


if __name__ == "__main__":
    unittest.main()
