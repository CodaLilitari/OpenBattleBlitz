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

### Reproduce the four extra recordings

The [generator](../tools/make_replay_variants.py) starts with four of the unmodified inputs above. It checks their exact bytes and verifies the generated inputs against the files we used with the original Windows Projector. Use the current source checkout for this step. `bb_headless` from the [0.3.0 release](https://github.com/CodaLilitari/OpenBattleBlitz/releases/tag/v0.3.0) works with these inputs. The output directories must be new.

```bash
python3 -B tools/make_replay_variants.py "$SCENARIOS" "$REPORT/inputs-extra"
python3 -B tools/run_replays.py "$B/bb_headless" "$GAME_ZIP" "$REPORT/inputs-extra" "$REPORT/vm-extra" \
  --manifest tests/replay_variants.json

# Optional private static build
python3 -B tools/run_replays.py "$B/bb_headless_static" "$GAME_ZIP" "$REPORT/inputs-extra" "$REPORT/static-extra" \
  --manifest tests/replay_variants.json --static
python3 -B tools/verify_replay.py "$REPORT/static-extra" --against "$REPORT/vm-extra" \
  --expect tests/replay_variants.json
```

The [extra manifest](../tests/replay_variants.json) checks 13,078 ticks and 15 selected Projector states. These 15 checks are separate from the 274 browser observations. Only the decoded input ID comes from the port. The expected state and picture digests come from the archived Projector runs. The original 26 scenarios remain the default.

The table compares **two original-player recordings per row**, before and after the indicated input change. Tick numbers identify the first change in each channel. The clock stayed equal throughout. The first change in each stage hash also appeared in the corresponding RGB digest.

| Variant and source | Change | Random state | Stage picture | Score frame |
|---|---|---:|---:|---:|
| `robin_alt_seed` from `win_robin_vs_jinx` | Seed 20261226 | 1 | 648 | 1,449 |
| `chain_alt_seed` from `unlock_chain_2` | Seed 37 | 1 | 728 | 1,445 |
| `pause_by_key` from `menus_misc` | Replace the Resume click with P | 1,298 | 1,282 | Unchanged |
| `short_taps` from `summons_robin` | Press and release 55 times within one tick per tap, at offsets of 3 and 24 ms | 826 | 669 | 1,243 |

The two seed changes moved the final score frame from 204 to 886 and 726 respectively. Resuming with P changed the picture 16 ticks before the random states diverged. A score-frame comparison alone would miss that input change entirely.

At 0.3.0 we compared all 30 recordings against eight headless runners. These comprised the Windows and Linux bytecode and static builds, both distributed desktop runners and the two Android native runners. All eight matched the four original-player fields on 81,412 ticks apiece. They share a single set of 30 recordings. Original sound was disabled in this set.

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
- The reference archive has SHA-1 `b41c01eeedcef3c707decef5a52ffeff7de93dd5`. The 13-file identity is `3e7c90520298a32c458860a784ac9a7a9d752367`. For each required basename from `src/extract/director_loader.cpp` in lexical order, append the lowercase filename, one space, its lowercase SHA-1 and a newline. `contentSha1` is the SHA-1 of this sequence. `--require-reference` requires the individual file identities, so unpacking or recompressing the same files is fine. These identifiers distinguish revisions.
- Per tick, observe the score frame, virtual milliseconds, 32-bit RNG state, screen, fighter IDs, pause flag, selected fighter's victory count, unlock and defeat masks and whether a fight exists. In a fight also compare the round, round state, clock, wins, positions, HP, move, state, direction, move phase and pending move arguments. Mask character 1 is ID 1. `fbHash` is the legacy 64-bit FNV-1a variant with one step per 32-bit ARGB word, over the whole 600×400 framebuffer. A hash match is a compact diagnostic. It does not compare audio or the scaled window.
- `--require-static` requires all handler identities to match the loaded data. Successful replay must dispatch compiled handlers and execute zero bytecode handlers. Registration coverage and actual dispatch are separate. The reference has 374 scripts and 1,812 registered handlers. Coverage does not mean every handler ran. `--check-data` stops before execution.

## README screenshots

The gallery at the top of the README shows four unmodified 600×400 stage frames from the Windows bytecode runner. Each decoded RGB image matched the SHA-256 recorded for its tick by the instrumented Windows Projector. The hashes below cover packed RGB bytes in row order, top to bottom. Window decorations, the OS pointer, scaling and PNG compression are outside this comparison.

| Stage capture | Recording | Tick | Original RGB SHA-256 |
|---|---|---:|---|
| [The Battle Blitz title screen with both teams](screenshots/title.png) | `win_robin_vs_jinx` | 28 | `883a6828c3188bfff79ebdce78032900ec469a60b113c10dc7e341976b51a5c2` |
| [Gizmo unlocked after Robin defeats Jinx](screenshots/selection.png) | `win_robin_vs_jinx` | 2380 | `c59657330853ce09c3659d2fe51d6402c8be159a1316250526114a42a6400122` |
| [Robin and Jinx fighting beside a bus](screenshots/robin-vs-jinx.png) | `win_robin_vs_jinx` | 933 | `6f65690ac74ccf04b9d63621697aaf3d04079e7c1335463b2e46a58e891ddd5a` |
| [Raven calls Robin into the fight against Jinx](screenshots/raven-summon.png) | `summons_raven` | 776 | `901601db765a939a8335ae586304b082ac8cfb1e45196f40ec5747859fab9f13` |

Run these from the repository root with the same recordings and package used above. Each output filename contains the tick and score frame.

```bash
"$B/bb_headless" "$GAME_ZIP" --require-reference --scenario "$SCENARIOS/win_robin_vs_jinx.json" \
  --dump 28,933,2380 --out "$B/robin-shots"
"$B/bb_headless" "$GAME_ZIP" --require-reference --scenario "$SCENARIOS/summons_raven.json" \
  --dump 776 --out "$B/raven-shots"
```

## Animation and platform checks

The reference archive contains 24 Director files including the wrapper and empty casts. A cast inventory found 91 FilmLoops in `game.dcr` and no digital video members or separate movie files. In `win_robin_vs_jinx`, ticks 407 through 468 stayed on score frame 584 while one sprite cycled through four FilmLoop frames. Both the original and 2× views showed three distinct pictures in that cycle. This checks a moving sequence through the display filter. It does not measure every animation.

Run `make BUILD_DIR="$B" test` for the controller and mobile tests. For the optional game-dependent cases use

```bash
"$B/bb_player_tests" "$GAME_ZIP"
"$B/bb_mobile_tests" "$OBB_HOME"
```

Use a private installation with both packs enabled for the second command. The first drives the original title, character selection and Fight buttons with simulated controller inputs, then checks for a punch in combat. The second checks presentation, suspension and touch routing through the mobile player. These checks cover the native implementation. [Android instrumentation](android.md#build-an-apk) separately tests the activity and its Java input paths.

On ARM64, the MP3 decoder rounds half-integer samples to the nearest even value to match the x86 conversion used to generate the audio recipe. Both Android architectures reproduced the same 135 private WAV files and 20 digit images as desktop. The tests include positive and negative half samples. A change in decoded samples can invalidate a recipe even when the source MP3 and number of samples are identical.

The Android headless and setup probes use the same NDK core objects as the player. Build with `make -f android/native.mk OUT="$OUT/ndk" ABI=x86_64 checks headless` or substitute `arm64-v8a`. These separate Bionic binaries link static API 29 startup files and run on a compatible Linux host or under QEMU user mode. The shared libraries in the APK target API 26. Compare the headless traces using the same procedure as for desktop. Only the original unscaled stage is compared to Projector frames. This does not time a physical screen, audio device or controller.

## Testing the interactive players

- `make BUILD_DIR="$B" win64-tests` builds a console test for Windows. Run `bb_win32_tests.exe` on Windows. It checks 11 client sizes in each of the original and 2× views using a hidden test window. It covers every client pixel and mouse hit on a solid stage, key repeat for F2 through F6, multi-slot XInput, lost focus, and WinMM startup and streaming errors. The gamepad and WinMM drivers are simulated. While focused, a worker samples a connected XInput device separately from rendering, with a requested interval of 4 ms. The game thread requests at most 8 ms of sleep between polls while connected. The worker uses a high-resolution waitable timer when available. OS scheduling and device updates can still hide taps shorter than the sampling gap.
- `make BUILD_DIR="$B" sdl-tests` runs a Linux test with two virtual gamepads, covering taps, simultaneous inputs, a keyboard holding the same action, focus changes and unplugging the current pad. It skips the virtual failover test if physical joysticks are present.
- `make BUILD_DIR="$B" test` exercises the shared tick scheduler. Events that arrive during a short stall wait for their own deadlines. When the next frame is over seven frame periods late, the schedule resumes from the current wall time. The test also checks that muted audio advances and that switching to silent timing preserves loops and the remaining duration of effects.

Simulated input checks exercise the native controls separately from the [recorded inputs](#reproduce-the-four-extra-recordings). They leave physical response time and controller feel unmeasured.

### Does sound playback change the replay?

We also ran all 30 inputs on Linux with an instrumented bytecode runner. A local observer replaced the silent clock with the native mixer and mixed 1,470 stereo frames after each tick. For every tick, it took the SHA-256 of the 600×400 stage as packed RGB in row order. We supplied the observer only with the game and inputs. After each run, all **81,412** hashes matched the corresponding original-player RGB digests, and the 274 standard gameplay checkpoints passed. This checks game behavior with the mixer active. It cannot compare the complete sound mix or reproduce hardware scheduling.

### Optional picture and audio

The [pack guide](enhancements.md) explains the file formats and how to repeat the checks. `make test` includes synthetic PNG and WAV fixtures, switches during a loop, overlap, clipping, original hit masks, and a data-free check of the sound recipe and installer. The [private setup test](setup.md#verification) checks all three digit scales against your own source. For a real recording, compare the stage trace with and without packs. Compare a separate `--dump` from the same tick to inspect the final enhanced picture.

For an installed sound pack, run `bb_audio_tests <package> <sound-directory>`. This checks original playback, the selected replacements and their end times, including mute and resume on loops. Run `bb_headless` with `--mix-audio` or `--sounds <sound-directory>` to exercise the mixer over a replay. The output hash covers the samples from this player before the audio device.

### First-run setup and the enhanced picture

On Windows and Linux, the [private installer test](setup.md#verification) checks the generated packs by content. For tick 933 of `win_robin_vs_jinx`, the Linux bytecode player used the installed originals and both recipe-built packs. Its [1200×800 output](screenshots/robin-vs-jinx-hd.png) matched the earlier private HD render byte for byte. The decoded RGB SHA-256 is `575cc4b419cf0fc1b81adb44bfec4c172c018e7386157a3c6c13ab894e930b21`. Compare it to the [original stage at that tick](screenshots/robin-vs-jinx.png). The higher-resolution image is an optional presentation of this port. The original Projector comparison remains at 600×400.

With both generated packs selected, Windows and Linux bytecode and static runners each passed all 30 recordings. The four fields measured by the controlled Projector matched for 81,412 ticks per build. The 274 gameplay checkpoints passed separately. All 30 in-memory mixer receipts per build matched the earlier HD pack runs. The original-player traces did not supply mixed audio.

The [setup screenshot](screenshots/setup.png) shows the Linux GTK window with an example path and both switches at their fresh-install defaults. The [quick settings screenshot](screenshots/quick-settings.png) shows the running SDL2 player at 1280×720 with both HD packs loaded. The menu freezes the game clock while it is open.

The [Android setup screen](screenshots/android-setup.png) is the app's own view on the 1280×720 API 26 test emulator before a ZIP was selected. The [older API 34 check](https://github.com/CodaLilitari/OpenBattleBlitz/actions/runs/52079698363) used a 2204×1080 surface. In a separate private run, both Android architectures matched the same 81,412 controlled ticks on score frame, virtual milliseconds, RNG state and stage hash. Both also passed the 274 gameplay checkpoints and matched the desktop port's 30 HD mix receipts. ARM64 used QEMU user mode and x86-64 ran directly on Linux. These checks do not measure phone performance.

A separate private test ran the app on an Android 8.0 (API 26) x86-64 emulator at 1280×720. It supplied the original ZIP directly to the document result handler, built both packs, opened quick settings with a simulated right stick click, switched the panels by touch, resumed with Back and returned to setup. It then relaunched with both packs off. This exercises the import after selection. The system file picker and physical hardware remain untested.

The player requests an RGBA8888 surface. Without that request the emulator reduced the stage to 32 red, 64 green and 32 blue levels. A PixelCopy capture of the HD title after the fix contained 253 red, 248 green and 250 blue levels inside the stage. The test waits for visible stage content or the menu header and selection colors before saving a frame. It excludes the side panels from its color check.

## Versus checks

Versus is an extension of the native player. There is no multiplayer Projector recording to compare against. The [edition survey](editions.md) documents the ten original characters and hidden keyboard commands. The [Versus guide](versus.md) explains how to play with the four guests. The [availability experiment](editions.md#fighter-availability-after-a-win) looks at the original solo selection screen separately.

Start in the source tree on Linux. Set `B` to an external build directory without spaces, `GAME_ZIP` to your own copy, and `INSTALL_ROOT` to a local setup with both packs enabled. The network tests use loopback and temporary ports. The protocol and lobby tests in `net-tests` and `test` work without game data.

```bash
make -j2 BUILD_DIR="$B" test net-tests
make -j2 BUILD_DIR="$B" GAME_ZIP="$GAME_ZIP" versus-tests room-tests "$B/bb_capture_versus"
"$B/bb_hub_tests" "$GAME_ZIP"
"$B/bb_mobile_tests" "$INSTALL_ROOT"
"$B/bb_versus_tests" "$GAME_ZIP" --art
"$B/bb_versus_tests" "$GAME_ZIP" --powers
"$B/bb_versus_tests" "$GAME_ZIP" --matrix > "$B/linux-pairs.txt"
"$B/bb_capture_versus" "$INSTALL_ROOT" "$B/new-gallery"
```

* **Fighters.** The matrix exercises all 196 ordered pairs, including 14 mirrors. Each runs for 139 ticks, with both players pressing Power on the same tick. It checks the selected IDs, independent sprite channels, active fight, visible members and both recharges. The output records P1, P2, arena and state checksum. Each pair gets one of the five arenas. This is an opening sequence per pairing. Separate tests check complete rounds, a two-round result, the winning name and player number in a mirror, distinct guest poses, sound and returning to the suspended solo movie.
* **Shared camera.** Both players could agree on a result with one fighter offscreen. In Moonlit Ruins, Blackfire and Terra activate their powers together on tick 110. Blackfire repeats hers every 120 ticks. Before the camera fix, Terra's sprite reached x=604 on the 600-pixel stage at tick 271 and eventually x=872. The regression checks both visible sprite positions and damage. Other tests walk in opposite directions on every stage and cover a fast retreat from CPU Cyborg. These checks concern Versus only.
* **Gizmo.** A [report from the browser port's author](https://www.reddit.com/r/teentitans/comments/1x8lwcb/teen_titans_battle_blitz_web_port/) prompted a separate local test. With seed 12349, Beast Boy stuns CPU Gizmo during takeoff. Before the fix, the AI chose to land from ground level at tick 346. At tick 351 he was 40 pixels below the floor and continued falling. In VS CPU, returning to ground stun or idle clears his flight flag. The fixture also checks an uninterrupted flight and landing. The original campaign scripts are unchanged. This test establishes behavior in our player. I have no separate Projector trace for this input.
* **Powers.** The power test checks all 14 fighters, holding a button through recharge, movement and damage, jumping or escaping Terra's ground marker, blocking, hit recovery and a CPU opponent. Agreement on scripted inputs cannot settle match balance.
* **Effects.** Streaks, marks and ground cracks belong under the fighters. With your game files, the lobby test fires Cross Step and Iron Rush together and compares every display pixel below the scoreboard at both picture sizes. An effect that shows on top of a fighter or a hit fails the test. It also watches the gauge go dark, flash and stay lit. The drawing is display only, so match checksums cannot change.
* **Peers.** The room test runs direct and through the standalone relay. It checks independent picks, delayed input, a completed fight, rematch and leaving. A deliberately divergent simulation must stop at the first disagreement. `tests/test_peers.py` also starts two separate processes and compares their periodic state observations and final result. The Linux and Windows processes agreed through tick 3,144. A separate Linux and Android x86-64 Bionic run agreed on the same match. These tests ran on one machine. Real internet latency, NAT traversal and physical devices remain unmeasured.
* **Android.** Build the [standalone NDK checks](#animation-and-platform-checks) with the additional `versus-checks` target for `versus` and `room`. A separate [instrumentation run](android.md#build-an-apk) used an API 26 x86-64 emulator. The Android player joined a Linux peer via a forwarded local port. The host observed Blackfire's power from the emulated touch controls and the test disconnected during the first round. That check verifies the mobile input path. A repeat with the local English movie renamed to `BattleBlitz.dcr` and the Linux peer using `game.dcr` also passed. The setup tests exercise both names and reject ambiguous pairs on disk and in ZIP files.

For Windows, cross-compile `win64-net-tests win64-hub-tests win64-versus-tests win64-room-tests` and run the corresponding `bb_*_tests.exe` programs on Windows. To check both desktop static paths, build `versus-static-tests win64-versus-static-tests` with `GAME_ZIP` set. Use `bb_versus_tests_static` or its `.exe` counterpart and put `--require-static` last, including on matrix runs. Compare the output line by line, ignoring carriage returns. Keep these binaries private.

```bash
# Example with Windows interoperability enabled in WSL
python3 tests/test_peers.py "$B/bb_room_tests" "$GAME_ZIP" \
  --guest "$B/bb_room_tests.exe" --guest-game "$(wslpath -w "$GAME_ZIP")"
```

### Guest art and lettering

The [gallery tool](../tools/capture_versus.cpp) starts the movie, waits 30 ticks and enters Versus through the title button. It records the following frames from the player with the same source and both packs installed. Ticks here count frames in the Versus room. They start over for each fight.

| Frame | What to look for |
| --- | --- |
| [Menu](screenshots/versus-menu.png) and [roster](screenshots/versus-roster.png) | The 600×400 menu uses tall lettering. The 1200×800 picker places the guests beside the ten original face crops. |
| [Power clash](screenshots/versus-powers.png) at 139 | Blackfire and Terra trigger Dark Nova and Fault Line in Moonlit Ruins. |
| [Crossover](screenshots/versus-crossover.png) at 132 | Slade catches Red X on the rooftop. |
| [Scale](screenshots/versus-slade.png) at 117 | Slade and Robin stand on the same ground plane with one camera. |
| [Contact](screenshots/versus-red-x.png) at 142 | The test holds Right and taps Z. It requires the punch cel, Robin's hit reaction and a drop in health before saving the picture. On the English package Robin went from 1,000 to 950 HP. |
| `versus-sisters.png` and `versus-terra.png` at 117 | The same run also writes Blackfire alongside Starfire and Terra alongside Jinx for comparison. |

The [guest art test](../tests/test_versus_art.hpp) checks 41 Red X, 23 Blackfire, 34 Terra and 52 Slade fight cels, including 26 alternate Cyborg poses. It also checks four standing figures and four portraits. Both palettes have keyed 1× art and an independent 2× alpha layer. It checks the figure silhouettes for disconnected pieces, clipped borders and changes to source art. It leaves 92 damage masks alone. The checks measure coverage and geometry. Judging a face or an animation still requires looking at it.

Slade’s first standing cel measures 205 pixels high at 1×. The painted figure fills 203 rows. Robin fills 153 rows and Cyborg fills 171. The test counts visible rows, so adding a transparent border cannot pass the height check. It requires Slade to stand at least 25% taller than Robin and taller than Cyborg and the other guests. His boots must stay within two original pixels of Cyborg’s ground line. The test checks both Cyborg pose banks, both palettes and both display scales. The difference varies as the fighters move.

The [letter sampler](../src/platform/movie_type.hpp) reads the English menu, ending and score artwork in memory. It supplies 25 capital letters and ten digits at three sizes and both display scales. W also uses a stencil to keep its stems legible. Q, punctuation and pre-install headings use the player's own narrow alphabet. The [name renderer](../src/platform/versus_lettering.hpp) samples the slanted selection titles and the separate gold victory letters. Scoreboard artwork used for ordinary text is independent of the optional replacement score and clock digits. The [lobby tests](../tests/test_hub.cpp) check the sources, coverage and widths with and without an installed movie.

The [Android match](screenshots/android-versus.png) is a 1280×720 capture of the running app with both sets of controls visible. All Versus frames show the player extension. Only the [original stage captures](#readme-screenshots) above have Projector RGB references.

### Compare complete Versus matches

The source tests extend the [0.3.0 player](https://github.com/CodaLilitari/OpenBattleBlitz/tree/v0.3.0) with two optional modes. Use the current test sources for these commands. The release players do not need a patch.

After the 139-tick opening, two deterministic input routines approach, block, jump, strike and use powers at different intervals. A run fails if a tick goes missing, the fighter identity changes, the fighters share a sprite channel, an active sprite loses its member or leaves the stage horizontally, a body falls below the floor, nobody takes damage or the fight fails to end with a consistent score within 12,500 ticks. Sprite checks measure the anchor, so a cape or effect can still extend past the edge.

```bash
# Build with your own original as in the section above.
make -j2 BUILD_DIR="$B" GAME_ZIP="$GAME_ZIP" versus-tests versus-static-tests
vm="$B/bb_versus_tests"
compiled="$B/bb_versus_tests_static"

# A quick first check. Blackfire vs Terra.
"$vm" "$GAME_ZIP" --trace-pair 12 13 > "$B/vm-12-13.log"
"$compiled" "$GAME_ZIP" --trace-pair 12 13 --require-static > "$B/static-12-13.log"
python3 -B tests/compare_versus.py "$B/vm-12-13.log" "$B/static-12-13.log"

# All 196 matches. Add a P1 number after --matches for a 14-fight batch.
"$vm" "$GAME_ZIP" --matches > "$B/vm-matches.txt"
python3 -B tests/compare_versus.py tests/versus-0.3.0.txt "$B/vm-matches.txt"
"$compiled" "$GAME_ZIP" --matches --require-static > "$B/static-matches.txt"
python3 -B tests/compare_versus.py "$B/vm-matches.txt" "$B/static-matches.txt"
```

The [0.3.0 baseline](../tests/versus-0.3.0.txt) records one row per match on the English reference data. It lets a single build detect a gameplay regression even when two current builds agree. The rows preserve this port's results. They contain only numbers and supply no independent evidence about the original single-player game. Keep the old baseline when intentionally changing the Versus rules, then document the first changed matchup and what caused it.

The [comparator](../tests/compare_versus.py) prints JSON. Exit 0 means the records agree. Exit 1 reports the first differing pair and field. A summary has no tick-by-tick evidence, so its `firstDifference.tick` is `null`. Rerun that pair with `--trace-pair P1 P2` on both builds to find the first recorded tick and values. Exit 2 indicates unusable input, including incomplete batches, mismatched pair IDs, gaps, inconsistent timing or a broken checksum chain. The [data-free tests](../tests/test_versus_records.py) exercise all three outcomes.

* A match row records P1, P2, arena, state at tick 139, elapsed ticks, rounds, active ticks, first damage tick, winner, each side's wins, final state, the running checksum of all tick states, and the smallest and largest active sprite x coordinates. The first four fields match `--matrix`. Winner IDs 1 and 2 indicate a seat, 3 a draw.
* A trace prepends one line per tick with both input masks, round, phase, both health values and state checksum. The masks use punch 1, kick 2, left 4, right 8, down 16, up 32 and power 64. Tick 1 is the first completed update.

On the English reference data, all 196 fights finished on Windows and Linux in both bytecode and compiled runs. Both standalone Android binaries also completed all 196 matches, x86-64 directly and ARM64 under QEMU. A continuous Linux run reproduced the combined per-fighter batches. All 15 fields agreed for every pair. Each run covered 285,539 ticks, including 206,565 in active combat. A third round occurred 42 times. The active anchors stayed between x=60 and x=540. P1 won 137 matches and P2 won 59. The two seats use different input routines, so these counts cannot rank the fighters.

Four complete traces agreed on the four desktop paths and both standalone Android native paths (x86-64 and ARM64 under QEMU). Robin vs Robin took 1,266 ticks, Blackfire vs Terra 1,177, Red X vs Slade 1,317 and Slade vs Red X 1,206. These 4,966 ticks per path check internal consistency, independently of the original single-player evidence.

### Network conditions

Two Linux release players joined the same local relay. With the HD pack on one side and original graphics on the other, both displayed Blackfire winning 2–0 against Terra. They started a rematch and returned to the suspended solo game. A separate room test diverged on purpose and stopped at tick 13.

With three ticks of input delay, Linux vs Windows and Linux vs Android x86-64 also completed the same scripted 3,144-tick direct fight through a local proxy that varied delivery time and introduced periodic stalls. Each retained all 32 baseline observations and final checksum `3966727247`. The Android ARM64 and x86-64 test processes reproduced the baseline together with a longer test deadline for emulation. These are local checks of ordered input delivery. An internet match still depends on both connections, devices and routing.

## Sound loop checks

Sound is disabled in the controlled Projector replays. For a separate measurement we ran the unmodified Windows Projector from the reference package under Wine on a private virtual display, with a paced 44,100 Hz stereo output. No game clock, random state or game outcomes were supplied to that player. A calibration pulse train checked output pacing. The measurement concerns **repeat periods**. It does not establish the timing of every effect or the sound heard at a speaker.

We compared recurring windows of the player's output. For mixed fight audio, we located a decoded region from the local package at both possible output phases, then measured the distance between repeated correlation peaks. We looked for repeated intervals near the decoded duration. Short or noisy windows sometimes gave different peaks. For example, the central 90% of cast 23 member 67 repeated at 384,994 output frames three times, while shorter windows varied by up to two frames. Seven title-screen windows independently gave the same 1,412,348-frame interval.

| Cast | Member | Scene | Full decoded length at 44.1 kHz | Observed repeat period in output frames |
|---|---|---|---:|---:|
| 8 | 49 | Keyboard loop after a loss | 129,280 | 129,258 |
| 8 | 50 | Gizmo fight | 250,690 | 250,664 |
| 8 | 51 | Jinx fight | 500,036 | 500,006 |
| 8 | 52 | Plasmus fight | 192,424 | 192,408 |
| 8 | 53 | Mammoth fight | 162,780 | 162,774 |
| 8 | 55 | Titans victory | 256,446 | 256,442 |
| 8 | 56 | Title | 1,412,376 | 1,412,348 |
| 16 | 143 | Cyborg’s cannon | 16,578 | 16,538 |
| 18 | 50 | Beast Boy’s gallop | 25,342 | 25,314 |
| 19 | 132 | Jinx fight | 376,954 | 376,924 |
| 20 | 166 | Gizmo fight | 477,474 | 477,472 |
| 21 | 123 | Mammoth fight | 264,718 | 264,688 |
| 22 | 82 | Cinderblock fight | 329,772 | 329,736 |
| 23 | 67 | Plasmus fight | 385,024 | 384,994 |

The mixer uses a model inferred from these intervals. Truncate the header duration to whole milliseconds, round to the nearest output frame and finish the current source sample. The model applies to loops only. It predicts the observations for the supplied 22,050 Hz regions. The original player's internal implementation remains unknown.

Four more measurements tested that model. The keyboard and Titans cues each gave the same period in three separate sections (0–4%, 4–8%, 8–12%). Cyborg’s cannon can stop partway through its second pass. In three attacks we aligned short sections, subtracted their offsets in the source and measured a gap of 16,538 frames each time.

Beast Boy’s gallop usually stops on impact. Pressing **P** during a charge kept the sound running. We also paused during Cyborg’s cannon. Matching the central 90% of each sample across two paused attacks per character gave ten gaps of 25,314 frames for the gallop and thirteen of 16,538 for the cannon. Short sections sometimes matched unrelated sounds, so we looked for agreement across multiple sections or repetitions.

To test the native mixer in memory, use the same reference package as for the replays. These commands never open a sound device or save decoded audio.

```bash
make BUILD_DIR="$B" GAME_ZIP="$GAME_ZIP" audio-tests
make BUILD_DIR="$B" win64-audio-tests
```

On Windows run `bb_audio_tests.exe path\to\ttbattleblitz.zip`. Both versions check the decoded lengths of 135 sounds and scan for one exact lag across both channels of each loop, including mute and resume across a loop boundary. All 14 measured periods are fixtures in `tests/test_audio.cpp`. An unrecognized loop or a period mismatch fails the test. Pass a sound pack as the second argument to repeat the sample, period, mute and phase checks on replacements too. The CSV keeps one row per original loop. The program reports the replacement count separately.

### Volume and fades

The unmodified player also exposed DirectSound volume calls through Wine’s audio diagnostics. Three independent sessions each produced the same two fades. We compared all 24 and 30 steps, in order, with the settings requested by the native scripts. All 162 observations matched a whole-decibel conversion. Script values 179, 153 and 127 correspond to −4, −5 and −7 dB.

The native mixer keeps the script value for reads. It treats zero as silent and for values 1 through 255 uses `floor(20 * log10(value / 255))` dB. The synthetic tests use signed samples to catch incorrect gain on either channel. A separate local sweep of all 256 values agreed between the native platforms. Only the levels exercised by the original sessions have direct evidence. These tests cover volume requests and gain, leaving the full resampler, speaker response and perceived latency open.

## Regression cases

| Recording | Expected observation |
|---|---|
| `win_robin_vs_jinx` | Jinx reaches zero HP at 1,448 and 2,088. At 2,289 the game returns to selection, records opponent 6 as defeated and unlocks 7. |
| `unlock_chain_1` | Without OPENALL, selection advances to opponents 7 and 8 at ticks 2,289 and 4,734. |
| `unlock_chain_2` | At 813 the enemy move phase is 2. Selection is active at the click on 2,538. After two matches, opponents 8 and 9 are marked defeated and 10 is selected by 5,285. OPENALL has already unlocked the roster. |
| `unlock_chain_3` | The campaign victory counter reaches 1 at 4,474. This recording also uses OPENALL. |
| `menus_misc` | A click resumes play at 1,284. Leaving via the menu and Esc returns to selection at 1,565 and 2,101. |
| `summons_robin` and `walk_cross` | The enemy's queued move argument is 4 at 775 and 930 respectively. Unlinked casts must not influence collision checks. |

`make test` also builds a tiny made-up DLL and movie, then damages one offset, length or count at a time. The loader must reject the file or leave out the damaged part. It must not crash, hang or reserve gigabytes of memory. The cases cover the DLL's folders, text, scripts, the score, pictures, sound lengths and nested settings. None of them need game data.

These controlled tests cover the listed inputs. The Projector clock is supplied by the harness. The separate audio and simulated input checks above have narrower scope. They leave physical devices, display timing, the full audio mix and long sessions open. Preserve failure traces and their inputs. Update expectations only from an identified independent source.
