# OpenBattleBlitz

OpenBattleBlitz runs the original *Teen Titans: Battle Blitz* (This Is Pop / Cartoon Network, 2003) package in a native C++20 Director 8 runtime. Windows x64 uses GDI, WinMM and XInput. Linux uses SDL2. The normal players execute the Lingo bytecode in your copy of the game. You can also compile the scripts locally for ahead-of-time execution.

**Bring your own game files.** This project includes the runtime and verification tools. Game data, artwork, audio, external casts and generated game scripts stay local.

## Play

1. Supply `ttbattleblitz.zip` or an extracted directory with `game.dcr`, `Dirapi.dll` and all 11 `char_*.cct` casts. The reference ZIP has SHA-1 `b41c01eeedcef3c707decef5a52ffeff7de93dd5`. Keep only one copy of each required file under the chosen directory.
2. On Windows, build this revision or extract a [Windows release](../../releases). Place the ZIP beside `OpenBattleBlitz.exe` and launch it, use `Setup-and-Play.cmd`, or select the ZIP or movie when prompted. You can also drop the package on the running window.
3. On Linux, pass the game path as an argument, for example `build/OpenBattleBlitz /path/to/ttbattleblitz.zip`.

The loader reads palette resources from `Dirapi.dll` as data. It rejects missing, empty, ambiguous or unusable required files. Repacking a ZIP or extracting it preserves its reference status when all 13 required files are identical. Modified data is marked in the title. Use `bb_headless <package> --check-data --require-reference` to check the files before testing.

### Controls

| Action | Keyboard or mouse | XInput on Windows |
|---|---|---|
| Move | Left / Right | D-pad or left stick |
| Jump | Up | Up |
| Block / crouch | Down | Down or either shoulder |
| Punch | Z | X or A |
| Kick | X | B or Y |
| Pause / resume a fight | **P** | **Start** |
| Leave the fight for selection | **Esc** | **Back** |
| Use menus | Left click | Use the mouse |
| Mute / unmute | F5 | |
| Fullscreen | F11, also Alt+Enter on Windows | |
| Sharp / smooth scaling on Windows | F2 | |

Esc leaves the current fight. Press P to pause, then P again or click Resume. The players preserve queued keyboard event times when mapping presses into a 30 Hz tick. With a connected XInput controller and focus, the Windows player requests at most 8 ms of sleep between polls. Long frames and OS scheduling can still delay input. Physical latency and combo timing under load need live tests.

## Build from source

Use a C++20 compiler, GNU Make and Python 3.9 or later for the verifier tests. On Linux or WSL, install MinGW-w64 for Windows targets and SDL2 development headers with pkg-config for the Linux player. These examples use a separate build directory with no spaces. Without `BUILD_DIR`, Make writes to `build/`.

```bash
OUT=$(mktemp -d)
make -j2 BUILD_DIR="$OUT" "$OUT/bb_headless" "$OUT/bb_recomp" test
make -j2 BUILD_DIR="$OUT" linux
make -j2 BUILD_DIR="$OUT" win64
```

The Windows target builds the player, headless runner and recompiler. You can build the optional static runners for both platforms and the Windows static player with your local data.

```bash
GAME_ZIP=/path/to/ttbattleblitz.zip
make -j2 BUILD_DIR="$OUT" GAME_ZIP="$GAME_ZIP" headless-static headless-win64-static win64-static
```

**Keep `generated/recomp_scripts.cpp` and all static builds private.** They contain game logic derived from your package. Regenerate after changing the data or updating the runtime. Distributable builds use the bytecode VM and require the player's own package.

## Verification

`make test` runs C++ runtime assertions and Python verifier tests without game data. On a Windows host you can also run `bb_win32_tests.exe` after building with `make BUILD_DIR="$OUT" win64-tests`. The [verification guide](docs/verification.md) covers the 26 pinned input recordings, expected gameplay outcomes, frame hashes, source identities and machine-readable first differences.

In a local test of this revision, the Windows and Linux bytecode and static builds matched the [instrumented original Projector](https://github.com/kodycode/tt-battle-blitz-port/blob/d59b3822d91453d255cc046413d1a77c1bb3e8f5/docs/VERIFICATION.md) on all 68,334 recorded ticks. We compared score frame, virtual milliseconds, RNG state and stage hash. The Windows bytecode runner also matched every RGB pixel of every 600×400 stage image. The recordings use a controlled clock and input stream with the original player's sound disabled.

The [browser port](https://github.com/kodycode/tt-battle-blitz-port/tree/d59b3822d91453d255cc046413d1a77c1bb3e8f5) supplied a separate set of 274 gameplay checkpoints. Its clock reads one millisecond early on 10,240 ticks against Projector. Audio fidelity, physical input latency, scaling and behavior outside these recordings still need independent tests. These results apply to this source revision only.

## Code guide

| Location | Purpose |
|---|---|
| `src/extract/` | ZIP and directory input, RIFX and Afterburner chunks, palettes, cast members, scores and scripts |
| `src/runtime/` | Lingo values, VM and dispatch, score and sprite lifetimes, 600×400 software stage and eight-channel audio mixer |
| `src/recomp/` | Lingo-to-C++ code generation and game file identity check |
| `src/platform/` | Win32 and SDL2 frontends, strict scenario parsing, deterministic headless playback and trace export |
| `src/third_party/` | Image, audio and JSON readers. See `NOTICE` for versions, local changes and attribution |
| `tests/` and `tools/` | Runtime tests, optional package tests, pinned checkpoints and replay tools |

## License & Legal Notice

OpenBattleBlitz is licensed under the **Apache License, Version 2.0** (`LICENSE`), subject to the **OpenBattleBlitz AI Attribution Addendum** (`LICENSE-ADDENDUM.md`) and attribution notices in `NOTICE`.

*Teen Titans: Battle Blitz* was developed by *This Is Pop* for Cartoon Network (2003). *Teen Titans* and all related characters and elements are trademarks of and copyright DC Comics and Cartoon Network / Warner Bros. Discovery. Macromedia Director and Shockwave are trademarks of Adobe Inc. This project is an independent clean-room preservation effort, is not affiliated with or endorsed by any of those parties, and contains no copyrighted game data.
