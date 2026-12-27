"""Data-free package checks. Run with the path to bb_hd_tests."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
from run_replays import pack_identity


class Packs(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def generate(self, scale):
        dest = self.root / f"clock {scale}x"
        command = [sys.executable, "-B", TOOLS / "make_hd_digits.py", dest, "--scale", str(scale)]
        subprocess.run(command, check=True, capture_output=True, timeout=60)
        return dest, command

    def test_digits(self):
        widths = {i: 8 for i in range(1, 11)}
        widths.update(enumerate([17, 16, 16, 16, 10, 16, 16, 17, 17, 16], 115))
        for scale in (2, 3, 4):
            with self.subTest(scale=scale):
                root, _ = self.generate(scale)
                manifest = (root / "textures.txt").read_bytes()
                header, *entries = manifest.decode("ascii").splitlines()
                self.assertEqual(header, f"OBB-TEXTURES-1 3e7c90520298a32c458860a784ac9a7a9d752367 {scale}")
                self.assertCountEqual(entries, [f"3 {i}" for i in widths])
                digest = hashlib.sha256(manifest)
                for entry in entries:
                    key = int(entry.split()[1])
                    data = (root / f"3-{key}.png").read_bytes()
                    digest.update(hashlib.sha256(data).digest())
                    self.assertTrue(data.startswith(b"\x89PNG\r\n\x1a\n"))
                    w, h = widths[key]*scale, (17 if key <= 10 else 33)*scale
                    self.assertEqual(struct.unpack(">2I5B", data[16:29]), (w, h, 8, 6, 0, 0, 0))
                    self.assertEqual(data[37:41], b"IDAT")
                    raw = zlib.decompress(data[41:41+int.from_bytes(data[33:37], "big")])
                    self.assertEqual(len(raw), (4*w+1)*h)
                    alpha = [raw[y*(4*w+1)+x*4+4] for y in range(h) for x in range(w)]
                    self.assertEqual((min(alpha), max(alpha)), (0, 255))
                    self.assertTrue(any(0 < a < 255 for a in alpha))
                self.assertEqual(pack_identity(root, "textures"), {"count": 20, "sha256": digest.hexdigest()})

    def test_no_overwrite(self):
        root, command = self.generate(2)
        path = root / "3-1.png"
        path.write_bytes(b"hand painted")
        self.assertNotEqual(subprocess.run(command, capture_output=True, timeout=30).returncode, 0)
        self.assertEqual(path.read_bytes(), b"hand painted")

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
