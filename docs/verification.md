# Replay verification

A successful process exit means the requested run completed. Use the checker to test the outcome. Keep the source revision, runner hash, game identity and exact input bytes with each result.

## What counts as evidence

| Comparison | What a pass establishes |
|---|---|
| Native VM against native static, or Windows against Linux | The builds agree on the exported fields and framebuffer hashes for the same input. They share code and can share bugs. |
| Native against the [pinned browser implementation](https://github.com/kodycode/tt-battle-blitz-port/tree/d59b3822d91453d255cc046413d1a77c1bb3e8f5) | Agreement with separately executed software. It also informed this project and shares the original game files. Agreement is useful regression evidence. |
| Published [Projector RNG samples](https://github.com/kodycode/tt-battle-blitz-port/blob/d59b3822d91453d255cc046413d1a77c1bb3e8f5/tests/lingo.test.ts#L30-L38) | The generator returns the expected 52 values in three seeded sequences. These are values attributed to the original player by their publisher. |
| Original Projector recordings | All four builds matched the [instrumented Projector](https://github.com/kodycode/tt-battle-blitz-port/blob/d59b3822d91453d255cc046413d1a77c1bb3e8f5/docs/VERIFICATION.md) on score frame, virtual milliseconds, RNG and stage hash across 26 scenarios. Direct RGB comparison also passed on the Windows bytecode path for all 68,334 frames. |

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

### What the pinned checks cover

The schema 2 manifest in `tests/replays.json` keeps the 274 browser-derived gameplay observations and adds two independent SHA-256 values per scenario from fresh original-player recordings. The `source` and `revision` identify Kody Thach's input set, browser code and recording harness. The instrumented Windows player came from the supplied archive. The player SHA-256 was `6f5a62293d7e2b44122e845c03ccd4f4418ff10d53904cc16b5216e5332c7d7f`. The movie SHA-256 was `15bb6555ad3fe958cc227fdb9a6c174cd5ea8f28be1dc8aa132bd2a9ef1f1e40`.

For each stream, hash the concatenation of one ASCII line per tick, in order, including the final LF. Use decimal integers without padding, a 1-based tick and an unsigned 32-bit RNG. The stage hash uses 16 lowercase hexadecimal digits. There are no spaces or header lines.

| Manifest field | Line format |
|---|---|
| `projectorStateSha256` | `tick,frame,ms,rngState\n` |
| `projectorFramesSha256` | `tick,fbHash\n` |

The normal runner checks both digests and gameplay checkpoints. Schema 1 files remain usable for older checkpoint-only tests. A digest failure alone has `firstDifference.tick` set to null. To locate the exact tick, add a matching per-tick trace using `--against`. A checkpoint failure identifies the first failed observation, which may be later than the cause.

### Compare a recorded reference

Use a separate run or a directory of same-named traces. For an original recording, follow the [upstream capture procedure](https://github.com/kodycode/tt-battle-blitz-port/blob/d59b3822d91453d255cc046413d1a77c1bb3e8f5/docs/VERIFICATION.md) with the exact input, a fresh Projector process, the scenario seed, the harness's virtual time and sound disabled. Preserve the unaltered log, source identities and PNGs in private external storage for the comparison. Start at the movie's first score cycle. Keep the same tick numbers and let both RNGs advance without intervention.

```bash
case_name=unlock_chain_2
# CAPTURE contains frames.json and frames/000001.png, frames/000002.png, ...
"$B/bb_headless" "$GAME_ZIP" --require-reference --scenario "$SCENARIOS/$case_name.json" \
  --trace-json "$REPORT/direct.json" --compare-frames "$CAPTURE/frames"
python3 -B tools/verify_replay.py "$REPORT/direct.json" \
  --against "$CAPTURE/frames.json" --expect tests/replays.json
# PROJECTOR_TRACES contains one normalized, same-named JSON file per recording.
python3 -B tools/verify_replay.py "$REPORT/vm" --against "$PROJECTOR_TRACES" --expect tests/replays.json
```

- The raw capture supplies `frame`, `ms` and `rngState` per tick. A normalized copy may add `fbHash` from each decoded RGB image with opaque alpha. Hash availability must be uniform. The checker validates `scenarioSha1` and `archiveSha1` when present and reports their availability. Check missing identities separately.
- `--compare-frames` reads stage-sized 8-bit RGB PNGs after each tick. It requires a scenario and a fresh JSON output, and excludes frame dumps. It writes totals and the first differing tick, zero-based x and y, and expected and actual packed RGB values (decimal integers with bit layout `0xRRGGBB`) to `frameComparison`. A mismatch returns 1 after completing the run. A missing or malformed image interrupts the run. Use the unscaled software stage for this comparison.
- The Python checker prints JSON and returns 0 for a pass, 1 for measured differences and 2 for unusable input. `--state-only` reports image differences without counting them against the Python verdict. A missing reference hash channel is null. Different seeds or durations, missing ticks, mixed execution and inconsistent identities fail validation. Unless `--case` is explicit, a directory compared with the manifest must contain exactly its cases.
- The enriched browser traces also carry fighter and progression fields. For diagnosis, pass `--against "$BROWSER_TRACES"` instead. This strict comparison is expected to **fail** against the pinned browser runs. At tick 12 Director reports 400 ms and the browser reports 399 ms. The old native accumulator repeated this drift on 10,240 ticks. Computing each boundary directly from the tick number corrected it. Across these 26 recordings the browser's remaining exported state and frame hashes agree.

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

## Testing the interactive players

`make BUILD_DIR="$B" win64-tests` cross-compiles a separate console test. Run `bb_win32_tests.exe` on Windows. It checks 11 hidden window layouts with an offscreen synthetic stage, the viewport border, mouse mapping, repeat key handling for F2 and F5, and the requested wait between controller polls. It needs no game files or controller. Allowing the loop to sleep for almost a full frame can hide a press and release between two XInput samples. The shorter wait applies only while the game has focus and a pad is connected. It leaves the 30 Hz simulation rate unchanged.

The local verification used four additional controlled recordings outside the pinned manifest. Repeating the Robin and chain 2 recordings with seeds 20261226 and 37 changed both endings. Replacing Resume with P resumed on tick 1,282. Moving 55 key releases to the press tick exercised 21 ms taps. All four native paths matched the original score frame, virtual clock, RNG state and stage hashes on the 13,078 additional ticks. Simulated input tests exercise the native controls separately. Those simulations cannot establish hardware response time or how the game feels to play.

## Regression cases

| Recording | Expected observation |
|---|---|
| `win_robin_vs_jinx` | Jinx reaches zero HP at 1,448 and 2,088. At 2,289 the game returns to selection, records opponent 6 as defeated and unlocks 7. |
| `unlock_chain_1` | Without OPENALL, selection advances to opponents 7 and 8 at ticks 2,289 and 4,734. |
| `unlock_chain_2` | At 813 the enemy move phase is 2. Selection is active at the click on 2,538. After two matches, opponents 8 and 9 are marked defeated and 10 is selected by 5,285. OPENALL has already unlocked the roster. |
| `unlock_chain_3` | The campaign victory counter reaches 1 at 4,474. This recording also uses OPENALL. |
| `menus_misc` | A click resumes play at 1,284. Leaving via the menu and Esc returns to selection at 1,565 and 2,101. |
| `summons_robin` and `walk_cross` | The enemy's queued move argument is 4 at 775 and 930 respectively. Unlinked casts must not influence collision checks. |

These controlled tests cover the listed inputs. The Projector clock is supplied by the harness. Original-player audio, real-time scheduling, physical input, window scaling and long sessions require separate evidence. Preserve failure traces and their inputs. Update expectations only from an identified independent source.
