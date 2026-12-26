# Replay verification

A successful process exit means the requested run completed. Use the checker to test the outcome. Keep the source revision, runner hash, game identity and exact input bytes with each result.

## What counts as evidence

| Comparison | What a pass establishes |
|---|---|
| Native VM against native static, or Windows against Linux | The builds agree on the exported fields and framebuffer hashes for the same input. They share code and can share bugs. |
| Native against the [pinned browser implementation](https://github.com/kodycode/tt-battle-blitz-port/tree/d59b3822d91453d255cc046413d1a77c1bb3e8f5) | Agreement with separately executed software. It also informed this project and shares the original game files. Agreement is useful regression evidence. |
| Published [Projector RNG samples](https://github.com/kodycode/tt-battle-blitz-port/blob/d59b3822d91453d255cc046413d1a77c1bb3e8f5/tests/lingo.test.ts#L30-L38) | The generator returns the expected 52 values in three seeded sequences. These are values attributed to the original player by their publisher. |
| Original Projector recordings | The checker accepts the [documented frames.json structure](https://github.com/kodycode/tt-battle-blitz-port/blob/d59b3822d91453d255cc046413d1a77c1bb3e8f5/docs/VERIFICATION.md) and compares frame, milliseconds and random state. No original full-length recording was available for this checkpoint. |

Following the [OpenOutwars replay approach](https://github.com/CodaLilitari/OpenOutwars/blob/e498b9baf2444e191917f211885a1e94cb1f098d/docs/traces.md), keep the evidence independent of the run being tested. Seed once before startup. Run all ticks without copying positions, random states or outcomes from a reference. Keep tick numbers aligned and report the first difference even when the runs later reconverge.

## Reproduce the checks

From the source tree, follow the [build instructions](../README.md#build-from-source). Set `$B` to the build directory. Set `$SCENARIOS` to the unmodified [26 recording files](https://github.com/kodycode/tt-battle-blitz-port/tree/d59b3822d91453d255cc046413d1a77c1bb3e8f5/verification/scenarios) at that revision. Preserve the original bytes and line endings. The inputs are credited under the [upstream terms](../tests/reference/LICENSE.txt). No game download is performed. Use fresh, external output directories.

```bash
B="$OUT"
GAME_ZIP=/path/to/ttbattleblitz.zip
SCENARIOS=/path/to/verification/scenarios
REPORT=$(mktemp -d)

make BUILD_DIR="$B" test
"$B/bb_headless" "$GAME_ZIP" --check-data --require-reference
python3 -B tests/test_package.py "$B/bb_headless" "$GAME_ZIP" \
  --inputs "$SCENARIOS" --recompiler "$B/bb_recomp"

python3 -B tools/run_replays.py "$B/bb_headless" "$GAME_ZIP" "$SCENARIOS" "$REPORT/vm"
python3 -B tools/run_replays.py "$B/bb_headless_static" "$GAME_ZIP" "$SCENARIOS" "$REPORT/static" --static
python3 -B tools/verify_replay.py "$REPORT/static" --against "$REPORT/vm" --expect tests/replays.json
```

For Windows, use Python 3 on Windows and the corresponding `.exe` paths. The bytecode tools, scripts and expectations can also be used from the unpacked Windows build. The package tests and static builds require a source checkout. A quick two-scenario check can use these commands in PowerShell.

```powershell
$run = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
python -B tools/run_replays.py .\bb_headless.exe $gameZip $scenarios $run --case win_robin_vs_jinx --case unlock_chain_2
python -B tools/verify_replay.py $run --expect tests/replays.json --case win_robin_vs_jinx --case unlock_chain_2
```

The runner checks each input's SHA-256 and writes one JSON trace per case and a `runs.jsonl` receipt with executable, input and trace SHA-256 values, mode, duration, event and dispatch counts. It verifies outcomes by default. `--collect-only` explicitly skips the outcome check. For the complete 26-case run, expect 5,966 input events, 68,334 ticks and 274 checkpoints per build. The optional `tests/test_package.py` uses disposable files to exercise missing members, empty and truncated files, ambiguous names, repacks, alternative path forms, modified content, aliased outputs and key parsing.

### Compare a recorded reference

Supply a trace from a separate run, or a directory of same-named JSON traces. The browser observations used here add the game, fighter and framebuffer fields below to the port's test-mode output. Its ordinary `frames.json` lacks those extra observations. Use the enriched capture or check the pinned outcomes. The native runner never regenerates its own expectations.

```bash
python3 -B tools/verify_replay.py "$REPORT/vm" --against "$BROWSER_TRACES" --expect tests/replays.json
python3 -B tools/verify_replay.py "$REPORT/vm/unlock_chain_2.json" --against "$PROJECTOR_FRAMES_JSON"
```

The checker prints JSON. Exit 0 means the selected checks passed, 1 means a measured difference, and 2 means the inputs could not support the comparison. `--state-only` keeps reporting frame hash differences but excludes them from pass/fail. A missing frame channel is reported as null. Different seeds, durations, missing ticks, mixed execution, invalid fields or inconsistent input identities fail validation. A directory plus `--expect` must contain exactly the listed cases unless `--case` is explicit.

For an original recording, retain its file and provenance. The first tick should be the game's first score cycle, without wrapper frames. The common fields are `tick`, `frame`, `ms` and `rngState`. Optional `scenarioSha1` and `archiveSha1` are checked when supplied. If absent, verify them separately. The tool reports whether they were present. The Projector comparison cannot establish full fighter state, audio or pixel equality. No tick offsets or per-tick reseeding are applied.

## Trace format and data identity

```bash
"$B/bb_headless" --inspect-scenario "$SCENARIOS/unlock_chain_2.json"
"$B/bb_headless" "$GAME_ZIP" --scenario "$SCENARIOS/unlock_chain_2.json" \
  --require-reference --trace-json "$REPORT/chain.json" --trace "$REPORT/chain.txt"
python3 -B tools/verify_replay.py "$REPORT/chain.json" --expect tests/replays.json
```

- The scenario object has an `events` array and optional `name`, `seed` (default 1) and `ticks` (default 60). Ticks start at 1. Mouse events use `move`, `down` or `up` and integer `x` and `y`. A `key` event has a recognized key name or numeric Mac key code (0 through 255), Boolean `down` and optional `subMs` from 0 through 1000/30. Omitted offsets are zero. Key transitions sort by time within each tick, retaining the recording order for ties. Unknown or duplicate fields fail.
- `scenarioSha1` identifies the raw input. `inputSha1` identifies the decoded event sequence, effective seed and duration. `--ticks` and `--seed` are useful for diagnosis. A shortened or overridden run cannot pass a differently pinned outcome. The two hashes distinguish harmless reformatting from a changed control stream.
- The reference archive has SHA-1 `b41c01eeedcef3c707decef5a52ffeff7de93dd5`. The 13-file identity is `3e7c90520298a32c458860a784ac9a7a9d752367`. For each [required basename](../src/extract/director_loader.cpp) in lexical order, append the lowercase filename, one space, its lowercase SHA-1 and a newline. `contentSha1` is the SHA-1 of this sequence. `--require-reference` requires the individual file identities, so unpacking or recompressing the same files is fine. These identifiers distinguish revisions.
- Per tick, observe the score frame, virtual milliseconds, 32-bit RNG state, screen, fighter IDs, pause flag, selected fighter's victory count, unlock and defeat masks and whether a fight exists. In a fight also compare the round, round state, clock, wins, positions, HP, move, state, direction, move phase and pending move arguments. Mask character 1 is ID 1. `fbHash` is the legacy 64-bit FNV-1a variant with one step per 32-bit ARGB word, over the whole 600×400 framebuffer. A hash match is a compact diagnostic. It does not compare audio or the scaled window.
- `--require-static` requires all handler identities to match the loaded data. Successful replay must dispatch compiled handlers and execute zero bytecode handlers. Registration coverage and actual dispatch are separate. The reference has 374 scripts and 1,812 registered handlers. Coverage does not mean every handler ran. `--check-data` stops before execution.

## Regression cases

| Recording | Expected observation |
|---|---|
| `win_robin_vs_jinx` | Jinx reaches zero HP at 1,448 and 2,088. At 2,289 the game returns to selection, records opponent 6 as defeated and unlocks 7. |
| `unlock_chain_1` | Without OPENALL, selection advances to opponents 7 and 8 at ticks 2,289 and 4,734. |
| `unlock_chain_2` | At 813 the enemy move phase is 2. Selection is active at the click on 2,538. After two matches, opponents 8 and 9 are marked defeated and 10 is selected by 5,285. OPENALL has already unlocked the roster. |
| `unlock_chain_3` | The campaign victory counter reaches 1 at 4,474. This recording also uses OPENALL. |
| `menus_misc` | A click resumes play at 1,284. Leaving via the menu and Esc returns to selection at 1,565 and 2,101. |
| `summons_robin` and `walk_cross` | The enemy's queued move argument is 4 at 775 and 930 respectively. Unlinked casts must not influence collision checks. |

Treat full original-player runs, real controller timing, live audio and long sessions as separate validation work. Preserve failure traces and the inputs that produced them. Avoid updating expected results solely because a native build changed.
