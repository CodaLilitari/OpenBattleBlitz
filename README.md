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

1. Get the latest successful [CI build on main](https://github.com/CodaLilitari/OpenBattleBlitz/actions/workflows/ci.yml?query=branch%3Amain) or [build from source](#build-from-source). Extract the entire `OpenBattleBlitz-win64` artifact. On Linux, unpack the `.tar.gz` inside `OpenBattleBlitz-linux-x64`. Keep the `recipes` folder beside the player. The older v0.1.0 release predates this setup.
2. Run **OpenBattleBlitz.exe** on Windows or **./OpenBattleBlitz** on Linux. Browse to your `ttbattleblitz.zip` or `game.dcr`. You can also drop the archive or paste a folder path.
3. Choose **HD picture**, **HD sound**, both or neither. Click **Set up and play**. The launcher checks all 13 original files, copies just those files into your local install and builds the selected packs offline. Both switches start off.

<p align="center">
  <a href="docs/setup.md"><img src="docs/screenshots/setup.png" width="650" alt="OpenBattleBlitz first-run window with an example ZIP and both optional packs selected"></a>
</p>

Next time, launch the player directly. Change your saved settings or rebuild a damaged pack with **Setup-and-Play.cmd** on Windows or `./OpenBattleBlitz --setup` on Linux. See the [setup guide](docs/setup.md) for supported files, local storage, repair and console commands.

For one session, pass a ZIP, `game.dcr` or game directory directly. The runtime labels modified packages in the title. Setup requires matching originals. The loader reads palette resources from `Dirapi.dll` as data.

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

| Setting | What changes |
|---|---|
| **HD picture** | Ink 2× follows edges across the entire picture at 1200×800. Twenty newly drawn score and timer digits replace the small original bitmaps. The stage and hit tests stay at 600×400. |
| **HD sound** | The local recipe builds all 135 sounds at 44.1 kHz. It adds estimated upper frequencies to 128 effects, voices and ambience. The seven music loops use only your recordings, resampled locally. |

Compare tick 933 of the bus fight at [original 600×400](docs/screenshots/robin-vs-jinx.png) and [HD 1200×800](docs/screenshots/robin-vs-jinx-hd.png). Both captures use the same inputs.

<details>
<summary>Show the 2× picture and replacement digits</summary>

<a href="docs/screenshots/robin-vs-jinx-hd.png"><img src="docs/screenshots/robin-vs-jinx-hd.png" alt="Robin and Jinx at tick 933 with the Ink 2× filter and new score and timer digits"></a>

</details>

Use **F3** to compare the picture in play. **F4** switches between the original and enhanced sound without restarting the current voice. The hotkeys change only the current session. With no texture pack, **F3** previews the Ink filter alone.

Setup needs no network connection, Python, GPU model or additional download. Custom 2×, 3× and 4× PNGs and 44.1 kHz WAV packs work too. See [pack formats and examples](docs/enhancements.md) and [how the recipe works](docs/setup.md#how-the-recipe-works).

## Build from source

Use GCC with C++20, GNU Make and Python 3.9 or later for the tests. Linux needs SDL2 2.0.18 or newer, GTK 3 and pkg-config. For Windows builds from Linux or WSL, use the POSIX threads variant of MinGW-w64. On Ubuntu, install `g++ make python3 pkg-config libsdl2-dev libgtk-3-dev g++-mingw-w64-x86-64-posix`.

These examples use a separate build directory with no spaces. Without `BUILD_DIR`, Make writes to `build/`.

```bash
OUT=$(mktemp -d)
export WIN_CXX=x86_64-w64-mingw32-g++-posix
make -j2 BUILD_DIR="$OUT" "$OUT/bb_headless" "$OUT/bb_recomp" test
make -j2 BUILD_DIR="$OUT" linux
make -j2 BUILD_DIR="$OUT" win64
python3 tools/package.py "$OUT" "$OUT/dist"
```

The combined build puts both players, `bb_setup`, the recipe, headless runners and recompilers in `$OUT`. The packaging step creates fresh Windows and Linux archives in `$OUT/dist`. You can build the optional static runners for both platforms and the Windows static player with your local data.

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
| `src/setup/` and `recipes/` | First-run windows, local installer, scoreboard geometry and original-dependent audio recipe |
| `src/recomp/` | Lingo-to-C++ code generation and game file identity check |
| `src/platform/` | Win32 and SDL2 frontends, strict scenario parsing, deterministic headless playback and trace export |
| `src/third_party/` | Image, audio and JSON readers. See `NOTICE` for versions, local changes and attribution |
| `tests/` and `tools/` | Runtime tests, optional package tests, pinned checkpoints and replay tools |

## License & Legal Notice

OpenBattleBlitz is licensed under the **Apache License, Version 2.0** (`LICENSE`), subject to the **OpenBattleBlitz AI Attribution Addendum** (`LICENSE-ADDENDUM.md`) and attribution notices in `NOTICE`.

*Teen Titans: Battle Blitz* was developed by *This Is Pop* for Cartoon Network (2003). *Teen Titans* and all related characters and elements are trademarks of and copyright DC Comics and Cartoon Network / Warner Bros. Discovery. Macromedia Director and Shockwave are trademarks of Adobe Inc. This independent clean-room preservation project has no affiliation with or endorsement from those parties. The gameplay screenshots depict the original game and remain subject to their owners’ rights. The runtime ships without game files.
