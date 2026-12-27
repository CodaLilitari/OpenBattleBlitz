#!/usr/bin/env python3
"""Compare locally owned Battle Blitz packages. Read metadata only, never launch a projector."""
import argparse
import base64
from collections import Counter
import hashlib
import json
from pathlib import Path
import subprocess
import zipfile

DIRECTOR_SUFFIXES = {".dir", ".dxr", ".dcr", ".cct", ".cst"}
LIMIT = 128 << 20

# Wayback CDX payload digests and original Content-Length, see docs/editions.md.
# These identify the main movie, independently of wrapper, casts or filename.
# They grant no runtime support or permission to skip original-file checks.
MOVIES = {
    (2194924, "RB3BHT2J4HYF7RAXEPZO3HP3EHB4FUUO"): "en",
    (1977039, "QXILUE5UWHLAOXKM5GR5WN7A6Z3OXP6K"): "pt-br-standard",
    (2581542, "HNQZ5G7EXASPH4GWNCKRUZSTNJMTDJSD"): "pt-br-villains",
    (1972364, "LIYQ7NV4AYAVEIHBP2QSHV5LUOPVQLDO"): "es-419-standard",
    (2584355, "X4WOX4KLXQCEDVULBAJ2XBVC6U6HRD37"): "es-419-villains",
}

# Two abnormally short US captures match prefixes of the complete English
# movie. Lengths below are measured on local input, not CDX record sizes.
ENGLISH_FRAGMENTS = {
    (430700, "5FQ7V6XBJSDJLN6HYHZLL2MVVTFACP5V"): "20071013164905",
    (200020, "PYXROZOLMU5AUE6ENA6B25TKMAJ2P4IT"): "20071023193048",
}


def cdx_digest(data):
    return base64.b32encode(hashlib.sha1(data, usedforsecurity=False).digest()).decode("ascii")


def inputs(path):
    if path.is_dir():
        for file in sorted(path.rglob("*")):
            if file.is_file() and file.suffix.lower() in DIRECTOR_SUFFIXES:
                if file.stat().st_size > LIMIT:
                    raise ValueError("Oversize Director file")
                yield file.name, file.read_bytes()
    elif path.suffix.lower() in DIRECTOR_SUFFIXES:
        if path.stat().st_size > LIMIT:
            raise ValueError("Oversize Director file")
        yield path.name, path.read_bytes()
    else:
        with zipfile.ZipFile(path) as z:
            for item in sorted(z.infolist(), key=lambda i: i.filename):
                base = Path(item.filename.replace("\\", "/"))
                if not item.is_dir() and base.suffix.lower() in DIRECTOR_SUFFIXES:
                    if item.file_size > LIMIT:
                        raise ValueError("Oversize Director entry")
                    yield base.name, z.read(item)


def inspect(probe, path):
    entries = []
    terms = Counter()
    total = 0
    for name, data in inputs(path):
        total += len(data)
        if total > 512 << 20 or len(entries) >= 256:
            raise ValueError("Please select one game folder or archive at a time")
        # CDX encodes the payload SHA-1 as uppercase base32. Keep the stronger
        # SHA-256 for local file comparisons. No network access is needed.
        cdx = cdx_digest(data)
        row = dict(file=name, sha256=hashlib.sha256(data).hexdigest(), file_bytes=len(data),
                   cdx_sha1=cdx, archive_match=MOVIES.get((len(data), cdx)))
        fragment = ENGLISH_FRAGMENTS.get((len(data), cdx))
        if fragment:
            row["incomplete_capture"] = fragment
        if row["archive_match"] == "en":
            row["matching_prefixes"] = [
                {"capture": date, "bytes": size, "cdx_sha1": digest}
                for (size, digest), date in ENGLISH_FRAGMENTS.items()
                if size < len(data) and cdx_digest(data[:size]) == digest
            ]
        if probe is not None:
            run = subprocess.run([probe], input=data, capture_output=True, timeout=60, check=True)
            row.update(json.loads(run.stdout))
            terms.update(row["named_chunks"])
        entries.append(row)
    if not entries:
        raise ValueError("No Director files found")
    summary = {"files": len(entries)}
    if probe is not None:
        summary["named_chunks"] = dict(sorted(terms.items()))
        for key in ("indexed", "readable", "scripts"):
            summary[key] = sum(e[key] for e in entries)
    result = {"schema": 1, "summary": summary, "files": entries}
    if probe is not None and any(e["file"].lower() in ("game.dcr", "battleblitz.dcr") for e in entries):
        run = subprocess.run([probe, "--package", path], capture_output=True, timeout=90)
        result["loaded"] = json.loads(run.stdout) if run.returncode == 0 else None
    return result


def compare(first, second):
    """Compare Director payloads, even across repacks, renames and duplicate basenames."""
    def inventory(report):
        return sorted((row["file"], row["sha256"]) for row in report["files"])

    left, right = inventory(first), inventory(second)
    delta = {"identical": 0, "renamed": [], "changed": [], "count_changes": None}
    # Reserve exact pairs before trying renames, then match remaining
    # basenames. Do not guess which duplicate changed if names are ambiguous.
    for row in left.copy():
        if row in right:
            delta["identical"] += 1
            left.remove(row)
            right.remove(row)
    for row in left.copy():
        other = next((pair for pair in right if pair[1] == row[1]), None)
        if other is not None:
            delta["renamed"].append([row[0], other[0]])
            left.remove(row)
            right.remove(other)
    delta["same_director_bytes"] = not left and not right
    for row in left.copy():
        name = row[0].casefold()
        candidates = [pair for pair in right if pair[0].casefold() == name]
        if len(candidates) == 1 and sum(pair[0].casefold() == name for pair in left) == 1:
            delta["changed"].append([row[0], candidates[0][0]])
            left.remove(row)
            right.remove(candidates[0])
    delta["only_first"] = [name for name, _ in left]
    delta["only_second"] = [name for name, _ in right]
    a, b = first.get("loaded"), second.get("loaded")
    if a and b:
        delta["count_changes"] = {
            name: [a[name], b[name]] for name in sorted(a.keys() & b.keys())
            if isinstance(a[name], int) and a[name] != b[name]
        }
    return delta


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="Original ZIP, game folder or Director file")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--probe", type=Path, default=Path("build/bb_edition_probe"))
    mode.add_argument("--identify", action="store_true",
                      help="Only compare fingerprints offline, without a compiled probe")
    parser.add_argument("--compare", type=Path, help="Second local package or movie")
    args = parser.parse_args()
    probe = None if args.identify else args.probe.resolve(strict=True)
    first = inspect(probe, args.game)
    if args.compare is None:
        print(json.dumps(first, indent=2))
    else:
        second = inspect(probe, args.compare)
        print(json.dumps({"schema": 1, "first": first, "second": second,
                          "comparison": compare(first, second)}, indent=2))
