#!/usr/bin/env python3
"""Reproduce the four extra Projector inputs from the pinned 26-scenario set."""
import argparse
import hashlib
import json
from pathlib import Path

TESTS = Path(__file__).resolve().parents[1] / "tests"
PARENTS = {"robin_alt_seed": "win_robin_vs_jinx", "chain_alt_seed": "unlock_chain_2",
           "pause_by_key": "menus_misc", "short_taps": "summons_robin"}


def transform(raw, name, seed):
    recording = json.loads(raw)
    recording.update(name=name, seed=seed)
    if name == "pause_by_key":
        # Replace only the Resume click. Preserve the other menu interactions.
        events = []
        for event in recording["events"]:
            t = event["tick"]
            if t in (1282, 1284):
                events.append(dict(tick=t, type="key", key="KeyP", down=t == 1282, subMs=5))
            elif t != 1280:
                events.append(event)
        recording["events"] = events
    elif name == "short_taps":
        # All 55 releases in this source follow the corresponding press by one tick.
        for event in recording["events"]:
            if event["type"] == "key":
                event["subMs"] = 3 if event["down"] else 24
                if not event["down"]:
                    event["tick"] -= 1
    return (json.dumps(recording, separators=(",", ":")) + "\n").encode("ascii")


def generate(inputs, output, base, cases):
    files = {}
    for name, parent in PARENTS.items():
        raw = (inputs / (parent + ".json")).read_bytes()
        if hashlib.sha256(raw).hexdigest() != base[parent]["sha256"]:
            raise ValueError(f"{parent}: expected the pinned input bytes, including line endings")
        data = transform(raw, name, cases[name]["seed"])
        if hashlib.sha256(data).hexdigest() != cases[name]["sha256"]:
            raise ValueError(f"{name}: generated input does not match the original recording")
        files[name] = data

    # Validate the entire set first. Never write into an existing directory.
    output.mkdir(parents=True, exist_ok=False)
    for name, data in files.items():
        with (output / (name + ".json")).open("xb") as out:
            out.write(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inputs", type=Path, help="Pinned verification/scenarios directory")
    parser.add_argument("output", type=Path, help="New directory for the four additional inputs")
    args = parser.parse_args()
    try:
        base = json.loads((TESTS / "replays.json").read_bytes())
        variants = json.loads((TESTS / "replay_variants.json").read_bytes())
        generate(args.inputs, args.output, base["cases"], variants["cases"])
    except (OSError, ValueError, KeyError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
