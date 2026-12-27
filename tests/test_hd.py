"""Data-free package checks. Run with the path to bb_hd_tests."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
from run_replays import pack_identity


class Packs(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def test_sound_receipt_and_paths(self):
        manifest = self.root / "sounds.txt"
        sample = self.root / "1-1.wav"
        header = b"OBB-SOUNDS-1 identity\n# partial pack\n\n"
        manifest.write_bytes(header + b"1 1\n")
        sample.write_bytes(b"version one")
        before = pack_identity(self.root, "sounds")
        sample.write_bytes(b"version two")
        self.assertNotEqual(before, pack_identity(self.root, "sounds"))
        for entry in (b"1 2", b"../1 1", b"1 1\n1 1", b"1 1 2"):
            manifest.write_bytes(header + entry)
            with self.assertRaises(ValueError):
                pack_identity(self.root, "sounds")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([Path(sys.argv.pop(1)).resolve(), Path(tmp) / "assets"], check=True, timeout=60)
    unittest.main()
