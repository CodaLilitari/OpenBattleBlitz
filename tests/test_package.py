#!/usr/bin/env python3
"""Optional local package and runner checks. Needs a user-supplied ZIP.

Only the selected files are staged, in an automatically removed temporary
directory. No downloads and no extraction to the source tree.
"""
import argparse
import hashlib
import json
import subprocess
import tempfile
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZIP_STORED, ZipFile

EXPECTED = {"game.dcr", "dirapi.dll"} | {
    "char_" + name + ".cct" for name in
    "robin beastboy starfire cyborg raven gizmo jinx mammoth plasmus cinderblock shared".split()
}
CODES = {"ArrowRight": 124, "KeyZ": 6, "ArrowDown": 125, "ArrowLeft": 123,
         "KeyE": 14, "KeyA": 0, "KeyL": 37, "KeyP": 35, "KeyX": 7, "KeyN": 45,
         "KeyO": 31, "ArrowUp": 126, "Escape": 53}


def check(condition, label):
    if not condition:
        raise AssertionError(label)


def run(args, tmp):
    runner, source = args.runner.resolve(strict=True), args.package.resolve(strict=True)
    manifest = json.loads(Path(__file__).with_name("replays.json").read_bytes())
    checks = []

    def call(label, *cmd, failure=None, cwd=tmp):
        result = subprocess.run([runner, *cmd], cwd=cwd, capture_output=True, text=True, timeout=45)
        if failure is None:
            check(result.returncode == 0, (label, result.stderr, result.stdout))
        else:
            check(result.returncode != 0 and failure.lower() in result.stderr.lower(),
                  (label, result.returncode, result.stderr))
        checks.append(label)
        return result.stdout

    # Read by basename into a fixed allowlist. Never use archive paths for writes.
    folder = tmp / "files"
    folder.mkdir()
    with ZipFile(source) as z:
        entries = {}
        for info in z.infolist():
            name = info.filename.replace("\\", "/").split("/")[-1].lower()
            if name in EXPECTED:
                check(name not in entries, "ambiguous input " + name)
                entries[name] = z.read(info)
                (folder / name).write_bytes(entries[name])
        check(set(entries) == EXPECTED, "input is missing required files")
    flags = ["--check-data", "--require-reference"]
    expected = call("source", source, *flags)
    check(call("directory", folder, *flags) == expected, "different directory identity")
    check(call("relative movie", "files/game.dcr", *flags) == expected, "different movie identity")
    # A bare movie filename must use the working directory, not an empty path.
    check(call("bare movie", "game.dcr", *flags, cwd=folder) == expected, "bare filename failed")
    call("trace aliases cast", folder, "--trace-json", folder / "char_shared.cct", failure="overwrite")
    call("trace aliases palette", folder / "game.dcr", "--trace", folder / "dirapi.dll", failure="overwrite")
    if args.recompiler:
        result = subprocess.run([args.recompiler.resolve(strict=True), folder, folder / "game.dcr"],
                                cwd=tmp, capture_output=True, text=True, timeout=45)
        check(result.returncode != 0 and "overwrite" in result.stderr.lower(), "unsafe recompiler output")
        checks.append("compiler output aliases movie")
    check(all((folder / k).read_bytes() == data for k, data in entries.items()), "game file changed")
    for name in sorted(entries):
        f = folder / name
        f.unlink()
        call("missing " + name, folder, "--check-data", failure=name)
        f.write_bytes(b"")
        call("empty " + name, folder, "--check-data", failure=name)
        f.write_bytes(entries[name][:12])
        call("truncated " + name, folder, "--check-data", failure=name)
        f.write_bytes(entries[name])
    for method in (ZIP_DEFLATED, ZIP_STORED):
        repack = tmp / ("repack-%d.zip" % method)
        with ZipFile(repack, "w", compression=method) as z:
            for name, data in sorted(entries.items(), reverse=True):
                z.writestr("nested/" + name.upper(), data)
        check(call("repacked " + str(method), repack, *flags) == expected, "different repack identity")
        call("trace aliases repack " + str(method), repack, "--trace", repack, failure="overwrite")
        with ZipFile(repack, "a") as z:
            z.writestr("game.dcr", entries["game.dcr"])
        call("duplicate ZIP " + str(method), repack, "--check-data", failure="duplicate")
    duplicate = folder / "other"
    duplicate.mkdir()
    (duplicate / "game.dcr").write_bytes(entries["game.dcr"])
    call("duplicate directory", folder, "--check-data", failure="duplicate")
    (duplicate / "game.dcr").unlink()
    changed = folder / "dirapi.dll"
    changed.write_bytes(entries["dirapi.dll"] + b"\x00")
    call("modified, strict", folder, *flags, failure="dirapi.dll")
    call("modified, exploratory", folder, "--check-data")
    call("static cannot use mismatched data", folder, "--check-data", "--require-static", failure="static")
    if "static handlers=0/" in expected:
        call("VM cannot claim static", source, "--check-data", "--require-static", failure="static")
    else:
        call("matching static table", source, "--check-data", "--require-static")
    call("unwritable trace", source, "--trace-json", tmp / "absent" / "test.json", failure="write trace")
    call("bad tick count", source, "--ticks", "2abc", failure="integer")
    call("typo in option", source, "--trcae", "foo", failure="unknown option")
    if args.inputs:
        total = 0
        for name, case in manifest["cases"].items():
            path = (args.inputs / (name + ".json")).resolve(strict=True)
            raw = path.read_bytes()
            check(hashlib.sha256(raw).hexdigest() == case["sha256"], "wrong input " + name)
            original = json.loads(raw)
            normalized = {k: original[k] for k in ("seed", "ticks", "events")}
            for ev in normalized["events"]:
                if ev["type"] == "key":
                    ev["key"] = CODES[ev["key"]]
                    ev.setdefault("subMs", 0)
            total += len(normalized["events"])
            got = json.loads(call("decode " + name, "--inspect-scenario", path))
            check(normalized == got, "different decoded events in " + name)
            for e in original["events"]:
                # Numeric key codes and reversed field order describe the same recording.
                ordered = dict(reversed(list(e.items())))
                e.clear()
                e.update(ordered)
            alt = tmp / "reordered.json"
            alt.write_text(json.dumps(original), encoding="utf-8")
            got = json.loads(call("reorder " + name, "--inspect-scenario", alt))
            check(got == normalized, "different reordered events in " + name)
    else:
        total = 0
    return {"passed": True, "calls": len(checks), "events": total, "checks": checks}


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("runner", type=Path)
    cli.add_argument("package", type=Path)
    cli.add_argument("--inputs", type=Path)
    cli.add_argument("--recompiler", type=Path)
    opts = cli.parse_args()
    with tempfile.TemporaryDirectory(prefix="bb-package-") as work:
        root = Path(work).resolve()
        check(not any((p / ".git").exists() for p in (root, *root.parents)),
              "Set the temporary directory outside any Git checkout")
        print(json.dumps(run(opts, root), indent=2))
