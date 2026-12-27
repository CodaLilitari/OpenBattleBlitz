# OpenBattleBlitz

Play *Teen Titans: Battle Blitz* on Windows x64 or Linux using your own copy of the 2003 game. OpenBattleBlitz runs the original Lingo bytecode in a native C++20 Director 8 runtime. You can also compile the scripts ahead of time with `bb_recomp`.

<p align="center">
  <a href="docs/screenshots/title.png"><img src="docs/screenshots/title.png" width="380" alt="The Battle Blitz title screen with both teams"></a>
  <a href="docs/screenshots/selection.png"><img src="docs/screenshots/selection.png" width="380" alt="Gizmo unlocked after Robin defeats Jinx"></a>
</p>
<p align="center">
  <a href="docs/screenshots/robin-vs-jinx.png"><img src="docs/screenshots/robin-vs-jinx.png" width="380" alt="Robin and Jinx fighting beside a bus"></a>
  <a href="docs/screenshots/raven-summon.png"><img src="docs/screenshots/raven-summon.png" width="380" alt="Raven calls Robin into the fight against Jinx"></a>
</p>

[How to reproduce these frames](docs/verification.md#readme-screenshots) · [Replay checks](docs/verification.md) · [Recomp tracker](.recomp.json)

**Bring your own game files.** The player needs the original package for its scripts, graphics and sound. The four screenshots above are documentation. Game files and generated scripts stay on your machine.

## Play

1. Supply `ttbattleblitz.zip` or an extracted directory with `game.dcr`, `Dirapi.dll` and all 11 `char_*.cct` casts. The reference ZIP has SHA-1 `b41c01eeedcef3c707decef5a52ffeff7de93dd5`. Keep only one copy of each required file under the chosen directory.
2. On Windows, build this revision or extract a [Windows release](https://github.com/CodaLilitari/OpenBattleBlitz/releases). Place the ZIP beside `OpenBattleBlitz.exe` and launch it, use `Setup-and-Play.cmd`, or select the ZIP or movie when prompted. You can also drop the package on the running window.
3. On Linux, pass the game path as an argument, for example `build/OpenBattleBlitz /path/to/ttbattleblitz.zip`.

The loader reads palette resources from `Dirapi.dll` as data. It rejects missing, empty, ambiguous or unusable required files. Repacking a ZIP or extracting it preserves its reference status when all 13 required files are identical. Modified data is marked in the title. Use `bb_headless <package> --check-data --require-reference` to check the files before testing.

### Controls

| Action | Keyboard or mouse | Controller (Windows XInput or Linux SDL2) |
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
| Sharp / smooth window scaling | F2 | |
| Original / enhanced picture | F3 | |
| Original / enhanced sound with a pack loaded | F4 | |

Press **P** or **Start** to pause and resume. **Esc** or **Back** returns to selection. Use the mouse for menus. The game uses the first available supported controller and can switch to another when you unplug it. A keyboard and a controller can share a control. It stays pressed until both release it.

Both players assign queued input to the corresponding 30 Hz tick after a short delay. Windows samples XInput on a separate thread while the game has focus. It requests a 4 ms interval for a connected pad. Linux reads SDL2 button and stick events. If the output device disappears, the game keeps sound timing running silently. Restart with an available output to hear it again.

## Optional graphics and sound

The player starts with the original picture and sound. Press **F3** to try a 2× edge filter on the whole frame. Press it again to return to the 600×400 stage. **F2** controls how the result fits your window.

You can replace individual bitmaps with 2×, 3× or 4× PNGs and individual sounds with 44.1 kHz WAVs. Each pack is optional. Here's how to try the 20 new score and timer digits with Python 3.9 or later. Pick a new output directory outside the source tree.

```bash
python3 tools/make_hd_digits.py ../blitz-digits
build/OpenBattleBlitz /path/to/ttbattleblitz.zip --textures ../blitz-digits
```

On Windows, use `py tools\make_hd_digits.py ..\blitz-digits` and `OpenBattleBlitz.exe ttbattleblitz.zip --textures ..\blitz-digits` from the extracted player directory. Add `--sounds DIR` to load your WAV pack. Use **F4** to switch sounds mid-fight. See the [pack guide](docs/enhancements.md) for file formats, controls and verification. The game archive stays unchanged.

## Build from source

Use a C++20 compiler, GNU Make and Python 3.9 or later for the verifier tests. On Linux or WSL, install MinGW-w64 for Windows targets and SDL2 2.0.18 or newer development headers with pkg-config for the Linux player. These examples use a separate build directory with no spaces. Without `BUILD_DIR`, Make writes to `build/`.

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

Run `make test` without game data. The [verification guide](docs/verification.md) also covers virtual gamepads on Linux, the Windows console tests, [sound loop checks](docs/verification.md#sound-loop-checks) and how to find the first differing tick in a replay.

| What we checked locally | Result |
|---|---|
| 26 recordings against the [instrumented original Projector](https://github.com/kodycode/tt-battle-blitz-port/blob/d59b3822d91453d255cc046413d1a77c1bb3e8f5/docs/VERIFICATION.md) | All 68,334 ticks matched on score frame, virtual time, RNG and stage hash on Windows and Linux in both bytecode and static builds. |
| Four additional recordings with changed seeds, pause input and short taps | All four builds matched the original on 13,078 more ticks. |
| Outcomes from the [browser port](https://github.com/kodycode/tt-battle-blitz-port/tree/d59b3822d91453d255cc046413d1a77c1bb3e8f5) | 274 gameplay checkpoints passed. Its clock is one millisecond early on 10,240 ticks compared with the original. |
| Separate tests with the original player’s sound enabled | The mixer matched all 14 measured loop periods and both volume fades. These tests cover repeat timing and level changes. |

The controlled recordings supply the clock and inputs and disable original-player sound. A previous direct RGB comparison also matched every 600×400 stage pixel on the Windows bytecode path. The results cover these inputs and files. Hardware latency, the complete audio mix and ordinary play outside these recordings remain open.

## Code guide

| Location | Purpose |
|---|---|
| `src/extract/` | ZIP and directory input, RIFX and Afterburner chunks, palettes, cast members, scores and scripts |
| `src/runtime/` | Lingo values, VM and dispatch, score and sprite lifetimes, 600×400 software stage, optional display layers and eight-channel audio mixer |
| `src/recomp/` | Lingo-to-C++ code generation and game file identity check |
| `src/platform/` | Win32 and SDL2 frontends, strict scenario parsing, deterministic headless playback and trace export |
| `src/third_party/` | Image, audio and JSON readers. See `NOTICE` for versions, local changes and attribution |
| `tests/` and `tools/` | Runtime tests, optional package tests, pinned checkpoints and replay tools |

## License & Legal Notice

OpenBattleBlitz is licensed under the **Apache License, Version 2.0** (`LICENSE`), subject to the **OpenBattleBlitz AI Attribution Addendum** (`LICENSE-ADDENDUM.md`) and attribution notices in `NOTICE`.

*Teen Titans: Battle Blitz* was developed by *This Is Pop* for Cartoon Network (2003). *Teen Titans* and all related characters and elements are trademarks of and copyright DC Comics and Cartoon Network / Warner Bros. Discovery. Macromedia Director and Shockwave are trademarks of Adobe Inc. This independent clean-room preservation project has no affiliation with or endorsement from those parties. The screenshots depict the original game and remain subject to their owners’ rights. The runtime ships without game files.
