"""Describe a three-platform release. Keep signing offline.

Only the player and the recipe are used by the desktop updater. The ZIP and
tarball stay complete, human-readable distributions. Their signed byte ranges
avoid processing paths, symlinks or commands from downloaded archive entries.
"""
import argparse
import gzip
from hashlib import sha256
import io
from pathlib import Path
import re
import struct
import tarfile
import zipfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
MAX = 64 << 20


def version():
    text = (ROOT / "src/platform/version.hpp").read_text(encoding="ascii")
    return re.search(r'playerVersion\[\]="(\d+\.\d+\.\d+)"', text)[1]


def read(file):
    if file.is_symlink() or not file.is_file() or not 0 < file.stat().st_size <= MAX:
        raise ValueError("Missing, linked or oversized release file")
    return file.read_bytes()


def record(data):
    if not 0 < len(data) <= MAX:
        raise ValueError("Invalid member size")
    return [len(data), sha256(data).hexdigest()]


def windows(raw):
    result = [0]
    with zipfile.ZipFile(io.BytesIO(raw)) as archive:
        for name in ("OpenBattleBlitz.exe", "recipes/hd-v1.obr"):
            key = "OpenBattleBlitz-win64/" + name
            entry = archive.getinfo(key)
            if archive.namelist().count(key) != 1 or entry.compress_type != zipfile.ZIP_DEFLATED or entry.file_size > MAX:
                raise ValueError("Unexpected ZIP entry")
            offset = entry.header_offset
            offset += 30 + sum(struct.unpack_from("<HH", raw, offset + 26))
            data = archive.read(key)
            if zlib.decompress(raw[offset:offset + entry.compress_size], -15) != data:
                raise ValueError("Wrong deflate range")
            result.extend([offset, entry.compress_size, *record(data)])
    return result


def linux(raw):
    if not raw.startswith(b"\x1f\x8b\x08\x00"):
        raise ValueError("Expected deterministic gzip header")
    with gzip.GzipFile(fileobj=io.BytesIO(raw)) as stream:
        expanded = stream.read(MAX + 1)
    if len(expanded)>MAX or zlib.decompress(raw[10:-8], -15) != expanded:
        raise ValueError("Unrecognized gzip layout")
    result = [len(expanded)]
    with tarfile.open(mode="r:", fileobj=io.BytesIO(expanded)) as archive:
        for name in ("OpenBattleBlitz", "recipes/hd-v1.obr"):
            key = "OpenBattleBlitz-linux-x64/" + name
            entry = archive.getmember(key)
            if archive.getnames().count(key) != 1 or not entry.isfile():
                raise ValueError("Unexpected tar entry")
            start = entry.offset_data
            data = expanded[start:start+entry.size]
            if data != archive.extractfile(key).read():
                raise ValueError("Wrong tar range")
            result.extend([start, entry.size, *record(data)])
    return result


def unsigned(base, number):
    if not re.fullmatch(r"(?:0|[1-9][0-9]{0,2})(?:\.(?:0|[1-9][0-9]{0,2})){2}", number):
        raise ValueError("Invalid player version")
    lines = ["OBB-UPDATE-1", "version " + number]
    for kind, suffix, fields in [("win64", ".zip", windows), ("linux-x64", ".tar.gz", linux),
                                  ("android", ".apk", lambda raw: [])]:
        data = read(base / ("OpenBattleBlitz-" + kind + suffix))
        lines.append(" ".join(str(x) for x in (kind, *record(data), *fields(data))))
    return ("\n".join(lines) + "\n").encode("ascii")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("release", type=Path)
    parser.add_argument("output", type=Path, help="New path for the unsigned bytes")
    args = parser.parse_args()
    doc = unsigned(args.release, version())
    with args.output.open("xb") as output:
        output.write(doc)
