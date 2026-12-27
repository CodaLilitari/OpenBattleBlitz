#!/usr/bin/env python3
"""Run the pinned inputs on a built bb_headless. Never download or extract game data."""
import argparse
import hashlib
import json
import re
import subprocess
import sys
import time
from pathlib import Path

MANIFEST = Path(__file__).resolve().parents[1] / "tests" / "replays.json"


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def pack_identity(folder, kind):
    """Bind the receipt to the manifest and to every declared asset in order."""
    source = folder / (kind + ".txt")
    if source.is_symlink() or not source.is_file() or source.stat().st_size > 1024*1024:
        raise ValueError(f"Missing or invalid manifest {source}")
    manifest = source.read_bytes()
    digest = hashlib.sha256(manifest)
    suffix = ".wav" if kind == "sounds" else ".png"
    paths = set()
    for line in manifest.splitlines()[1:]:
        row = line.strip()
        if not row or row.startswith(b"#"):
            continue
        if not re.fullmatch(rb"[0-9]+\s+[0-9]+", row):
            raise ValueError(f"Invalid {kind} manifest entry")
        cast, member = map(int, row.split())
        path = folder / (f"{cast}-{member}" + suffix)
        if path in paths or path.is_symlink() or not path.is_file() or path.stat().st_size > 64*1024*1024:
            raise ValueError(f"Invalid pack file {path}")
        digest.update(hashlib.sha256(path.read_bytes()).digest())
        paths.add(path)
    return {"count": len(paths), "sha256": digest.hexdigest()}


def run(args):
    inputs = json.loads(args.manifest.read_bytes())["cases"]
    selected = args.case or list(inputs)
    if not selected or not set(selected) <= set(inputs) or len(set(selected)) != len(selected):
        raise ValueError("Select one or more distinct case names from the manifest")
    runner = args.runner.resolve(strict=True)
    binary_hash = sha256(runner)
    package = args.package.resolve(strict=True)
    options = ["--require-reference"] + (["--require-static"] if args.static else [])
    packs = {}
    for kind in ("textures", "sounds"):
        folder = getattr(args, kind)
        if folder:
            packs[kind] = pack_identity(folder, kind)
            options.extend(["--"+kind, folder.resolve(strict=True)])
    if args.mix_audio:
        options.append("--mix-audio")
    for name in selected:
        path = args.inputs / (name + ".json")
        if sha256(path) != inputs[name]["sha256"]:
            raise ValueError(f"{path}: wrong input revision (preserve original line endings)")
    args.output.mkdir(parents=True, exist_ok=True)
    if any(args.output.iterdir()):
        raise ValueError("Use a new or empty output directory to preserve prior runs")
    results = []
    for name in selected:
        path = args.inputs / (name + ".json")
        trace = args.output / (name + ".json")
        cmd = [runner, package, *options, "--scenario", path, "--trace-json", trace]
        start = time.monotonic()
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=args.timeout)
        if result.returncode:
            raise ValueError(f"{name}: runner exited {result.returncode}: {result.stderr.strip()}")
        data = json.loads(trace.read_bytes())
        if data["scenario"] != name or len(data["ticks"]) != inputs[name]["ticks"]:
            raise ValueError(f"{name}: wrong or incomplete trace")
        if data["mode"] != ("STATIC-RECOMP" if args.static else "BYTECODE-VM"):
            raise ValueError(f"{name}: unexpected execution mode {data['mode']}")
        row = {"scenario": name, "mode": data["mode"], "ticks": len(data["ticks"]),
               "events": data["eventCount"], "input_sha256": sha256(path),
               "trace_sha256": sha256(trace), "runner_sha256": binary_hash,
               "elapsed_s": round(time.monotonic() - start, 3), "dispatch": data["dispatch"]}
        if packs:
            loaded = re.search(r"textures=(\d+) sounds=(\d+)", result.stdout)
            if not loaded or tuple(map(int, loaded.groups())) != tuple(
                    packs.get(k, {}).get("count", 0) for k in ("textures", "sounds")):
                raise ValueError(f"{name}: replacement count mismatch")
            row["packs"] = packs
        if args.mix_audio or args.sounds:
            mixed = re.search(r"Mixer: nonzero=(\d+) sampleHash=([0-9a-f]{16})", result.stdout)
            if not mixed:
                raise ValueError(f"{name}: missing mixer receipt")
            row["mixer"] = {"nonzero": int(mixed[1]), "sampleHash": mixed[2]}
        results.append(row)
        print(json.dumps(row), flush=True)
    for kind, receipt in packs.items():
        if pack_identity(getattr(args, kind), kind) != receipt:
            raise ValueError(f"The {kind} pack changed during playback")
    if sha256(runner) != binary_hash:
        raise ValueError("Runner changed while the suite was running")
    (args.output / "runs.jsonl").write_text(
        "".join(json.dumps(r) + "\n" for r in results), encoding="utf-8")
    # Keep collection success distinct from the verification result.
    if not args.collect_only:
        cmd = [sys.executable, "-B", Path(__file__).with_name("verify_replay.py"),
               args.output, "--expect", args.manifest]
        if args.case:
            for name in selected:
                cmd.extend(["--case", name])
        return subprocess.call(cmd)
    return 0


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("runner", type=Path)
    cli.add_argument("package", type=Path)
    cli.add_argument("inputs", type=Path, help="Unmodified verification/scenarios directory")
    cli.add_argument("output", type=Path, help="New external trace directory")
    cli.add_argument("--manifest", type=Path, default=MANIFEST)
    cli.add_argument("--static", action="store_true", help="Require exact static coverage, no VM fallback")
    cli.add_argument("--textures", type=Path, help="Load an optional PNG texture pack")
    cli.add_argument("--sounds", type=Path, help="Load an optional PCM pack and mix in memory")
    cli.add_argument("--mix-audio", action="store_true", help="Exercise active mixing with no device")
    cli.add_argument("--case", action="append", help="Run only this case (repeatable)")
    cli.add_argument("--timeout", type=int, default=180, help="Per-case deadline in seconds")
    cli.add_argument("--collect-only", action="store_true", help="Write traces without checking outcomes")
    try:
        return run(cli.parse_args())
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as exc:
        print(f"run_replays: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
