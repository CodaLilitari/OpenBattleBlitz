#!/usr/bin/env python3
"""Check native replay outcomes and compare aligned, independently recorded ticks.

Reports state and framebuffer results independently. Exits 0 for the requested
checks, 1 for a difference and 2 for unusable input. Uses only the Python stdlib.
"""
import argparse
import hashlib
import json
import math
import re
import sys
from pathlib import Path

NATIVE = "openbattleblitz"
SECONDARY = "kodycode"
ORIGINAL = "projector"
REFERENCE_ARCHIVE = "b41c01eeedcef3c707decef5a52ffeff7de93dd5"
REFERENCE_CONTENT = "3e7c90520298a32c458860a784ac9a7a9d752367"
BASE_FIELDS = ("frame", "ms", "rngState")
GAME_FIELDS = ("screen", "playerID", "enemyID", "paused", "victories",
               "unlockedPlayers", "unlockedEnemies", "defeatedEnemies", "inFight")
ROUND_FIELDS = ("roundNum", "roundState", "clock", "playerWins", "enemyWins")
ACTOR_FIELDS = ("x", "y", "health", "currMove", "state", "dir", "moveState", "nextMove", "nextMoveArg")


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def unique_pairs(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate JSON key {key}")
        result[key] = value
    return result


def bad_number(value):
    raise ValueError(f"non-finite JSON number {value}")


def read(path):
    try:
        return json.loads(path.read_bytes(), object_pairs_hook=unique_pairs, parse_constant=bad_number)
    except (OSError, ValueError) as exc:
        raise ValueError(f"{path}: {exc}") from exc


def integer(n, minimum=0):
    return type(n) is int and n >= minimum


def sha1(value):
    return isinstance(value, str) and re.fullmatch("[0-9a-f]{40}", value)


def flatten(tick, projector=False):
    result = {k: tick[k] for k in BASE_FIELDS}
    result["rngState"] &= 0xffffffff
    if projector:
        return result
    result.update({k: tick[k] for k in GAME_FIELDS if k != "inFight"})
    result["inFight"] = "fight" in tick
    if result["inFight"]:
        fight = tick["fight"]
        for k in ROUND_FIELDS:
            result["fight." + k] = fight[k]
        for role in ("player", "enemy"):
            for k in ACTOR_FIELDS:
                result[f"fight.{role}.{k}"] = fight[role][k]
    return result


def validate(data):
    require(isinstance(data, dict), "expected trace object")
    side = data.get("side")
    require(side in (NATIVE, SECONDARY, ORIGINAL), f"unknown trace side {side!r}")
    require(isinstance(data.get("scenario"), str), "missing scenario name")
    require(integer(data.get("seed"), -(1 << 31)) and data["seed"] < 1 << 31, "invalid seed")
    rows = data.get("ticks")
    require(isinstance(rows, list) and rows, "no recorded ticks")
    if side == ORIGINAL:
        require(data.get("complete", True) is True, "incomplete Projector capture")
        # A stock capture has no hashes. A normalized capture must supply all of them.
        with_hash = [isinstance(t, dict) and "fbHash" in t for t in rows]
        require(all(with_hash) or not any(with_hash), "partial Projector frame hashes")
        for key in ("scenarioSha1", "archiveSha1"):
            require(key not in data or sha1(data[key]), f"invalid {key}")
    else:
        require(sha1(data.get("scenarioSha1")) or (side == NATIVE and data.get("scenarioSha1") == ""),
                "missing input identity")
        require(sha1(data.get("archiveSha1")) or (side == NATIVE and data.get("archiveSha1") == ""),
                "missing package identity")
    if side == SECONDARY:
        require(sha1(data.get("revision")), "missing secondary reference revision")
    if side == NATIVE:
        require(integer(data.get("schema")) and data["schema"] == 1 and integer(data.get("tickCount"))
                and data["tickCount"] == len(rows), "incomplete native trace")
        require(sha1(data.get("inputSha1")) and sha1(data.get("contentSha1")), "missing native identity")
        require(type(data.get("referenceData")) is bool and integer(data.get("eventCount")), "bad metadata")
        require(data["referenceData"] == (data["contentSha1"] == REFERENCE_CONTENT),
                "inconsistent game file identity")
        require(data["archiveSha1"] != REFERENCE_ARCHIVE or data["referenceData"],
                "archive does not match its game files")
        coverage, calls = data["coverage"], data["dispatch"]
        require(all(integer(coverage[k]) for k in ("registered", "matched", "expected"))
                and 0 < coverage["expected"] and coverage["matched"] <= min(coverage["registered"], coverage["expected"]),
                "bad handler coverage")
        require(integer(calls["static"]) and integer(calls["bytecode"]), "bad dispatch counts")
        if data["mode"] == "STATIC-RECOMP":
            require(coverage["registered"] == coverage["expected"] == coverage["matched"]
                    and calls["static"] > 0 and calls["bytecode"] == 0, "incomplete static coverage or VM fallback")
        else:
            require(data["mode"] == "BYTECODE-VM" and not coverage["registered"] and not calls["static"]
                    and calls["bytecode"] > 0, "mixed or unexpected execution path")
    last_ms = -1
    for i, t in enumerate(rows, 1):
        try:
            require(isinstance(t, dict) and integer(t.get("tick")) and t["tick"] == i,
                    "missing, duplicate or reordered tick")
            require(integer(t["frame"], 1) and integer(t["ms"]) and t["ms"] >= last_ms,
                    "invalid frame or clock")
            last_ms = t["ms"]
            require(integer(t["rngState"], -(1 << 31)) and t["rngState"] < 1 << 32, "invalid RNG state")
            if side != ORIGINAL or "fbHash" in t:
                require(isinstance(t["fbHash"], str) and re.fullmatch("[0-9a-f]{16}", t["fbHash"]),
                        "invalid frame hash")
            if side == ORIGINAL:
                continue
            for field in ("unlockedPlayers", "unlockedEnemies", "defeatedEnemies"):
                require(isinstance(t[field], str) and re.fullmatch("[01]{10}", t[field]), "invalid " + field)
            for field in ("playerID", "enemyID", "screen", "victories"):
                require(integer(t[field]), "invalid " + field)
            require(t["paused"] is None or (integer(t["paused"]) and t["paused"] <= 1), "invalid pause state")
            if "fight" in t:
                fight = t["fight"]
                for k in ROUND_FIELDS:
                    require(integer(fight[k]), "invalid " + k)
                for role in ("player", "enemy"):
                    for field in ACTOR_FIELDS:
                        value = fight[role][field]
                        if field == "moveState" and value is None:
                            continue
                        require(type(value) in (float, int) and math.isfinite(value), f"invalid {role}.{field}")
        except (KeyError, TypeError, ValueError, OverflowError) as exc:
            raise ValueError(f"tick {i}: {exc}") from exc
    return data


def difference(tick, field, expected, actual):
    return {"tick": tick, "field": field, "expected": expected, "actual": actual}


def compare(native, reference):
    name = native["scenario"]
    side = reference["side"]
    project = side == ORIGINAL
    require(name == reference["scenario"], "different scenario names")
    require(native["seed"] == reference["seed"], "different seeds")
    if side == NATIVE:
        for key in ("inputSha1", "contentSha1", "eventCount"):
            require(native[key] == reference[key], f"different {key}")
    if side == SECONDARY or (project and "scenarioSha1" in reference):
        require(native["scenarioSha1"] == reference["scenarioSha1"], "different scenario files")
    if side == SECONDARY or (project and "archiveSha1" in reference):
        require((native["archiveSha1"] and native["archiveSha1"] == reference["archiveSha1"])
                or (native["referenceData"] and reference["archiveSha1"] == REFERENCE_ARCHIVE),
                "different game data")
    a, b = native["ticks"], reference["ticks"]
    require(len(a) == len(b), f"different durations: {len(a)} vs {len(b)}")
    hashes = "fbHash" in b[0]
    scope = list(BASE_FIELDS) + (["fbHash"] if hashes else [])
    result = {"reference": side, "scope": scope if project else "state and frame hashes",
              "stateMismatchTicks": 0, "firstState": None,
              "frameMismatchTicks": 0 if hashes else None, "firstFrame": None}
    if project:
        result["inputDigestAvailable"] = "scenarioSha1" in reference
        result["archiveDigestAvailable"] = "archiveSha1" in reference
    if side == SECONDARY:
        result["revision"] = reference["revision"]
    for i, (actual, expected) in enumerate(zip(a, b), 1):
        right, left = flatten(actual, project), flatten(expected, project)
        if right != left:
            result["stateMismatchTicks"] += 1
            if not result["firstState"]:
                # The inFight flag catches presence before any nested keys differ.
                key = next(k for k in left if k not in right or left[k] != right[k])
                result["firstState"] = difference(i, key, left[key], right.get(key))
        if hashes and actual["fbHash"] != expected["fbHash"]:
            result["frameMismatchTicks"] += 1
            if not result["firstFrame"]:
                result["firstFrame"] = difference(i, "fbHash", expected["fbHash"], actual["fbHash"])
    return result


def outcomes(native, spec):
    for field, source in (("scenarioSha1", "scenarioSha1"), ("inputSha1", "inputSha1"), ("seed", "seed"),
                          ("ticks", "tickCount"), ("events", "eventCount")):
        require(spec[field] == native[source], f"wrong {field} for pinned input")
    require(native["referenceData"], "pinned outcomes require reference game files")
    checked, failed, previous = 0, 0, 0
    first = None
    for check in spec["checks"]:
        tick = check["tick"]
        require(integer(tick, 1) and previous < tick <= len(native["ticks"]) and len(check) > 1,
                f"empty or unordered checkpoint {tick}")
        actual = flatten(native["ticks"][tick - 1])
        passed = True
        for field, expected in check.items():
            if field == "tick":
                continue
            if field not in actual or actual[field] != expected:
                passed = False
                first = first or difference(tick, field, expected, actual.get(field, "<missing>"))
        checked += 1
        failed += int(not passed)
        previous = tick
    require(checked and previous == spec["ticks"], "missing final checkpoint")
    return {"checkpoints": checked, "failedCheckpoints": failed, "firstOutcome": first}


PROJECTOR_KEYS = ("projectorStateSha256", "projectorFramesSha256")


def valid_digests(case):
    return isinstance(case, dict) and all(isinstance(case.get(k), str) and
        re.fullmatch("[0-9a-f]{64}", case[k]) for k in PROJECTOR_KEYS)


def projector_digests(rows):
    """Order-sensitive checks for every tick. See docs/verification.md for the wire format."""
    state, frames = hashlib.sha256(), hashlib.sha256()
    for row in rows:
        tick = row["tick"]
        rng = row["rngState"] & 0xffffffff
        state.update(f"{tick},{row['frame']},{row['ms']},{rng}\n".encode("ascii"))
        frames.update(f"{tick},{row['fbHash']}\n".encode("ascii"))
    return dict(zip(PROJECTOR_KEYS, (state.hexdigest(), frames.hexdigest())))


def pixel_check(native):
    """Validate the optional direct RGB comparison separately from tick hashes."""
    check = native["frameComparison"]
    require(isinstance(check, dict) and all(integer(check.get(k)) for k in
            ("frames", "pixels", "differentFrames", "differentPixels")), "invalid RGB check")
    total, pixels = check["frames"], check["pixels"]
    frames_bad, pixels_bad = check["differentFrames"], check["differentPixels"]
    require(total == len(native["ticks"]) and pixels >= total and pixels % total == 0
            and (not native["referenceData"] or pixels == total * 600 * 400), "incomplete RGB check")
    require(frames_bad <= total and frames_bad <= pixels_bad <= frames_bad * (pixels // total),
            "invalid RGB counts")
    first = check["first"]
    if not frames_bad:
        require(first is None, "unexpected RGB difference")
        return None
    require(isinstance(first, dict) and integer(first.get("tick"), 1) and first["tick"] <= total - frames_bad + 1
            and integer(first.get("x")) and integer(first.get("y"))
            and (not native["referenceData"] or (first["x"] < 600 and first["y"] < 400))
            and all(integer(first.get(k)) and first[k] <= 0xffffff for k in ("expected", "actual"))
            and first["actual"] != first["expected"], "missing or invalid first RGB difference")
    return {"field": "rgb", **{k: first[k] for k in ("tick", "x", "y", "expected", "actual")}}


def verify(native, reference=None, spec=None, state_only=False):
    validate(native)
    require(native["side"] == NATIVE, "first trace must be native")
    require(reference is not None or spec is not None, "select an expectation or reference")
    row = {"scenario": native["scenario"], "ticks": len(native["ticks"]), "mode": native["mode"]}
    if spec is not None:
        row.update(outcomes(native, spec))
    if reference is not None:
        row.update(compare(native, validate(reference)))
    # Report both channels even when only state is the pass/fail criterion.
    differences = [row.get("firstState"), row.get("firstOutcome")]
    if "frameComparison" in native:
        row["firstPixel"] = pixel_check(native)
        row["frameComparison"] = native["frameComparison"]
    if not state_only:
        differences.extend([row.get("firstPixel"), row.get("firstFrame")])
    row["firstDifference"] = min((d for d in differences if d), key=lambda d: d["tick"], default=None)
    # The compact manifest detects drift between gameplay checkpoints. A digest
    # alone cannot localize it. Preserve an exact tick from --against if available.
    if spec is not None and any(k in spec for k in PROJECTOR_KEYS):
        require(valid_digests(spec), "invalid Projector digests")
        actual = projector_digests(native["ticks"])
        row["projectorMatches"] = {k: spec[k] == actual[k] for k in PROJECTOR_KEYS}
        for key, matched in row["projectorMatches"].items():
            if not matched and not (state_only and key == "projectorFramesSha256") and not row["firstDifference"]:
                row["firstDifference"] = difference(None, key, spec[key], actual[key])
    row["passed"] = row["firstDifference"] is None
    return row


def run(args):
    manifest = read(args.expect) if args.expect else None
    if manifest is not None:
        require(integer(manifest["schema"]) and manifest["schema"] in (1, 2) and
                isinstance(manifest["cases"], dict) and manifest["cases"],
                "invalid or empty expectations")
        if manifest["schema"] == 2:
            require(all(valid_digests(c) for c in manifest["cases"].values()),
                    "expected whole-run Projector digests in every case")
        require(manifest["archiveSha1"] == REFERENCE_ARCHIVE and manifest["contentSha1"] == REFERENCE_CONTENT,
                "expectations target different game files")
    require(manifest is not None or args.against, "supply --expect, --against or both")
    if args.trace.is_dir():
        paths = {p.stem: p for p in args.trace.glob("*.json")}
        chosen = set(args.case) if args.case else set(paths)
        if manifest and not args.case:
            require(chosen == set(manifest["cases"]), "trace directory does not contain exactly the expected cases")
        if args.against and not args.case:
            require(chosen == {p.stem for p in args.against.glob("*.json")}, "trace sets differ")
        require(chosen and chosen <= set(paths), "missing requested traces")
        pairs = [(name, paths[name], args.against / paths[name].name if args.against else None)
                 for name in sorted(chosen)]
    else:
        require(not args.case, "use --case only for a directory")
        pairs = [(None, args.trace, args.against)]

    rows = []
    for name, path, other in pairs:
        try:
            trace = read(path)
            if name is not None:
                require(trace["scenario"] == name, "scenario name does not match file")
            spec = manifest["cases"][trace["scenario"]] if manifest else None
            ref = read(other) if other else None
            if manifest and ref and ref.get("side") == SECONDARY:
                require(ref["revision"] == manifest["revision"], "wrong secondary reference revision")
            rows.append(verify(trace, ref, spec, args.state_only))
        except (KeyError, TypeError, ValueError, AttributeError) as exc:
            raise ValueError(f"{path.name}: {exc}") from exc
    report = {"passed": all(r["passed"] for r in rows), "stateOnly": args.state_only,
              "cases": len(rows), "ticks": sum(r["ticks"] for r in rows),
              "checkpoints": sum(r.get("checkpoints", 0) for r in rows), "results": rows}
    print(json.dumps(report, indent=2))
    return 0 if report["passed"] else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path, help="Native JSON trace or directory")
    parser.add_argument("--against", type=Path, help="Reference capture or directory with matching names")
    parser.add_argument("--expect", type=Path, help="Pinned outcomes, e.g. tests/replays.json")
    parser.add_argument("--case", action="append", help="Check only this case in a directory (repeatable)")
    parser.add_argument("--state-only", action="store_true", help="Report but do not fail on pixel differences")
    try:
        return run(parser.parse_args())
    except (ValueError, KeyError, TypeError, OSError) as exc:
        print(json.dumps({"passed": False, "error": str(exc)}))
        return 2


if __name__ == "__main__":
    sys.exit(main())
