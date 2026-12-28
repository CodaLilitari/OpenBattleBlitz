# OpenBattleBlitz

Play *Teen Titans: Battle Blitz* on Windows x64, Linux x64 or Android using your own copy of the 2003 game. OpenBattleBlitz runs the original Lingo bytecode in a native C++20 Director 8 runtime. Desktop builders can also compile the scripts ahead of time with `bb_recomp`.

[Download](#play) · [Play Versus](#versus) · [Editions and hidden content](docs/editions.md) · [Build from source](#build-from-source)

<p align="center">
  <a href="docs/screenshots/title.png"><img src="docs/screenshots/title.png" width="380" alt="The Battle Blitz title screen with both teams"></a>
  <a href="docs/screenshots/selection.png"><img src="docs/screenshots/selection.png" width="380" alt="Gizmo unlocked after Robin defeats Jinx"></a>
</p>
<p align="center">
  <a href="docs/screenshots/robin-vs-jinx.png"><img src="docs/screenshots/robin-vs-jinx.png" width="380" alt="Robin and Jinx fighting beside a bus"></a>
  <a href="docs/screenshots/raven-summon.png"><img src="docs/screenshots/raven-summon.png" width="380" alt="Raven calls Robin into the fight against Jinx"></a>
</p>

[How to reproduce these frames](docs/verification.md#readme-screenshots) · [Replay checks](docs/verification.md) · [Recomp tracker](.recomp.json)

**Bring your own game files.** The player needs the original package for its scripts, graphics and sound. The screenshots document the original campaign and the new features. Your game files and generated scripts stay on your machine.

## Play

**[Get the latest release](https://github.com/CodaLilitari/OpenBattleBlitz/releases/latest)** and have your original `ttbattleblitz.zip` ready. Setup checks the 13 required files, copies just those files and builds the selected packs offline. **HD picture and HD sound start on.** Switch either off to keep that part of the original presentation. Updates and repairs preserve saved choices.

| Platform | Download | Start here |
|---|---|---|
| Windows x64 | [Windows ZIP](https://github.com/CodaLilitari/OpenBattleBlitz/releases/latest/download/OpenBattleBlitz-win64.zip) | Extract the whole folder and run `OpenBattleBlitz.exe`. |
| Linux x64 | [Linux tarball](https://github.com/CodaLilitari/OpenBattleBlitz/releases/latest/download/OpenBattleBlitz-linux-x64.tar.gz) | Unpack the archive, enter the folder and run `./OpenBattleBlitz`. See [runtime libraries](docs/setup.md#linux). |
| Android 8 or newer, ARM64 or x86-64 | [Signed APK](https://github.com/CodaLilitari/OpenBattleBlitz/releases/latest/download/OpenBattleBlitz-android.apk) | Install the APK. Tap **Choose ZIP and play** and select the original ZIP. [Android guide](docs/android.md) |

On desktop, keep `recipes` beside the player. Browse to the ZIP or the original movie (`game.dcr` or `battleblitz.dcr`), drag in the game folder or paste a path. Choose **Set up and play**.

<p align="center">
  <a href="docs/setup.md"><img src="docs/screenshots/setup.png" width="650" alt="OpenBattleBlitz first-run window with an example ZIP and both optional packs selected"></a>
</p>

<details>
<summary>See first run on Android</summary>

<a href="docs/android.md"><img src="docs/screenshots/android-setup.png" width="720" alt="Android landscape setup with HD picture and sound on and Choose ZIP and play"></a>

</details>

Subsequent desktop launches go straight to the game. Change saved options with **Setup-and-Play.cmd** or `./OpenBattleBlitz --setup`. On Android use the launcher's **Play** button after the first import. See the [setup guide](docs/setup.md) for supported files, storage, repair and console commands.

For one desktop session, pass a ZIP, the movie or the game directory directly. This bypasses saved packs and labels modified game data in the title. The loader reads `Dirapi.dll` as palette data.

## Versus

Choose **Versus** on the title screen, press **F8** or use **Quick settings → Versus**. Play a friend on one device, face the CPU or connect two players online. Choose any of **14 fighters** and **five arenas**, including mirror matches. First to two rounds wins. Choose **Solo** to return to your suspended campaign. Versus leaves solo progress alone.

<p align="center">
  <a href="docs/screenshots/versus-menu.png"><img src="docs/screenshots/versus-menu.png" width="380" alt="Versus menu with local, CPU, host, join and private relay options"></a>
  <a href="docs/screenshots/versus-roster.png"><img src="docs/screenshots/versus-roster.png" width="380" alt="Fourteen fighters and five arenas with Blackfire and Terra selected"></a>
</p>
<p align="center">
  <a href="docs/screenshots/versus-powers.png"><img src="docs/screenshots/versus-powers.png" width="380" alt="Blackfire fires Dark Nova as Terra marks the ground for Fault Line in Moonlit Ruins"></a>
  <a href="docs/screenshots/versus-crossover.png"><img src="docs/screenshots/versus-crossover.png" width="380" alt="Red X crosses behind Slade as Iron Rush lands on the rooftop"></a>
</p>

<p align="center">
  <a href="docs/screenshots/versus-slade.png"><img src="docs/screenshots/versus-slade.png" width="380" alt="Slade standing a head taller than Robin on the same street in Downtown"></a>
  <a href="docs/screenshots/versus-red-x.png"><img src="docs/screenshots/versus-red-x.png" width="380" alt="Red X lands a punch and Robin reels back in Downtown"></a>
</p>

The [new portraits and costumes](docs/versus.md#guest-fighters) follow the framing and poses of the installed movie. Slade stands a head taller than Robin. The player reads lettering from the original menus and scoreboard to draw the new controls, names and victory banners. [Reproduce the comparisons](docs/verification.md#guest-art-and-lettering).

**Red X, Blackfire, Terra and Slade** are new Versus guests. Each has a unique power. They share basic moves, sounds and AI with four of the original fighters. The [edition survey](docs/editions.md) explains what survived in the original files, including Slade's ending art, hidden keyboard commands and clues about earlier releases. You can [identify five archived movies offline](docs/editions.md#identify-a-local-copy-offline). The player currently supports the English package.

| Shared keyboard | Move, jump, block | Punch, kick, power |
|---|---|---|
| P1 | Arrow keys | Z, X, C |
| P2 | W A S D | F, G, H |

You can also use two controllers. On Android, **Local 2P** gives each player touch controls on their half of the screen.

<details>
<summary>See two players on one Android screen</summary>

<a href="docs/screenshots/android-versus.png"><img src="docs/screenshots/android-versus.png" width="720" alt="Blackfire and Terra on Android with separate P1 and P2 touch controls"></a>

</details>

**Online play** uses direct TCP or the included Windows and Linux `bb_relay`. Each player needs their own installation. Use the same release and game data. Both computers use P1 controls, even when joining as P2. Play with trusted peers on a private network. Traffic is unencrypted and the room code only pairs players. See [controls, powers and hosting instructions](docs/versus.md).

## Controls

| Action | Keyboard and mouse | Controller |
|---|---|---|
| Open Versus from solo | F8 or the title button | Quick settings → Versus |
| Navigate game menus | Click a button, or use Tab and arrows | D-pad or left stick |
| Select | Enter, Space or Z | A or X |
| Move, jump, block | Left / Right, Up, Down | D-pad or left stick. Either shoulder also blocks. |
| Punch, kick | Z, X | A or X, B or Y |
| Pause / resume a fight | P | Start |
| Return to selection from a fight | Esc | Back / Select |
| Open or close quick settings | F10 | Click the right stick (R3) |
| Resume from settings | Esc | Back or B |

Tap the original buttons on **Android**. In a fight, drag the direction pad and tap **Z** or **X** with another finger. **II** pauses the fight. **…** or Android Back opens quick settings. Turn off the touch pad there when using a controller.

### Quick settings and widescreen

<p align="center">
  <a href="docs/screenshots/quick-settings.png"><img src="docs/screenshots/quick-settings.png" width="720" alt="The F10 settings panel in a widescreen window with skyline art on either side of the stage"></a>
</p>

Opening settings holds gameplay and sound. Choose a row by mouse, touch or controller. Use left and right on the volume row. Desktop shortcuts work during play.

| Shortcut | Action |
|---|---|
| F2 | Sharp or smooth final scaling |
| F3 / F4 | Compare picture or sound with the original |
| F5 | Mute or unmute |
| F6 | Switch widescreen margins between the skyline and black |
| F11 | Fullscreen or windowed. Alt+Enter also works on Windows. |

The original 3:2 picture stays centered, with the same hit targets on wide displays. Filter, margins and master volume persist. F3, F4 and mute apply to the current session. Windows uses XInput. Linux uses SDL2. In solo play both support a keyboard alongside the first available controller and can switch pads after a disconnect. A control stays down until both release it.

**Automatic updates are off by default.** In the **Update** row, choose **Check now** to contact GitHub. On desktop, confirm a newer version with **Get**, then restart. Enabling **Auto update** lets the player check and stage signed releases at startup. Android asks for installation approval. [Update and rollback guide](docs/updates.md).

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

Use GCC with C++20, GNU Make and Python 3.9 or later for the tests. Linux uses SDL2 2.0.18 or newer, GTK 3, libcurl and OpenSSL. Cross-compile Windows with the POSIX threads variant of MinGW-w64. On Ubuntu install `g++ make python3 pkg-config libsdl2-dev libgtk-3-dev libcurl4-openssl-dev libssl-dev openssl g++-mingw-w64-x86-64-posix`. For Android follow [Build an APK](docs/android.md#build-an-apk).

These examples use a separate build directory with no spaces. Without `BUILD_DIR`, Make writes to `build/`.

```bash
OUT=$(mktemp -d)
export WIN_CXX=x86_64-w64-mingw32-g++-posix
make -j2 BUILD_DIR="$OUT" "$OUT/bb_headless" "$OUT/bb_recomp" test
make -j2 BUILD_DIR="$OUT" linux update-tests net-tests
make -j2 BUILD_DIR="$OUT" win64
python3 tools/package.py "$OUT" "$OUT/dist"
```

The combined build puts both players, `bb_setup`, `bb_relay`, the recipe, headless runners and recompilers in `$OUT`. The packaging step creates fresh Windows and Linux archives in `$OUT/dist`. You can build the optional static runners for both platforms and the Windows static player with your local data.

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
| [Four additional recordings](docs/verification.md#reproduce-the-four-extra-recordings) with changed seeds, pause input and short taps | All four desktop builds and both released desktop runners matched the original on 13,078 more ticks. |
| Android ARM64 and x86-64 native [headless checks](docs/verification.md#animation-and-platform-checks) | Both matched the same four original-player fields for all 81,412 ticks. The emulator test separately checks the first-run interface. |
| Outcomes from the [browser port](https://github.com/kodycode/tt-battle-blitz-port/tree/d59b3822d91453d255cc046413d1a77c1bb3e8f5) | 274 gameplay checkpoints passed. Its clock is one millisecond early on 10,240 ticks compared with the original. |
| [Versus tests](docs/verification.md#compare-complete-versus-matches) | All 196 pairings finished with matching results in Windows and Linux bytecode and static builds and standalone Android x86-64 and ARM64 tests. Four full fights also matched tick by tick on all six paths. Direct and relay play passed local tests. |
| Separate tests with the original player’s sound enabled | The mixer matched all 14 measured loop periods and both volume fades. These tests cover repeat timing and level changes. |

The controlled recordings supply the clock and inputs and disable original-player sound. A previous direct RGB comparison also matched every 600×400 stage pixel on the Windows bytecode path. The results cover these inputs and files. Hardware latency, the complete audio mix and ordinary play outside these recordings remain open.

## Code guide

| Location | Purpose |
|---|---|
| `src/extract/` | ZIP and directory input, RIFX and Afterburner chunks, palettes, cast members, scores and scripts |
| `src/runtime/` | Lingo values, VM and dispatch, score and sprite lifetimes, 600×400 software stage, optional display layers and eight-channel audio mixer |
| `src/setup/` and `recipes/` | First-run windows, local installer, scoreboard geometry and original-dependent audio recipe |
| `src/recomp/` | Lingo-to-C++ code generation and game file identity check |
| `src/platform/` | Desktop and mobile players, settings, input, Versus fights and networking, signed updates and headless traces |
| `android/` | Android setup, native bridge, display, touch input and audio |
| `src/third_party/` | Image, audio and JSON readers. See `NOTICE` for versions, local changes and attribution |
| `tests/` and `tools/` | Runtime tests, optional package tests, pinned checkpoints and replay tools |

## License & Legal Notice

OpenBattleBlitz is licensed under the **Apache License, Version 2.0** (`LICENSE`), subject to the **OpenBattleBlitz AI Attribution Addendum** (`LICENSE-ADDENDUM.md`) and attribution notices in `NOTICE`.

*Teen Titans: Battle Blitz* was developed by *This Is Pop* for Cartoon Network (2003). *Teen Titans* and all related characters and elements are trademarks of and copyright DC Comics and Cartoon Network / Warner Bros. Discovery. Macromedia Director and Shockwave are trademarks of Adobe Inc. This independent clean-room preservation project has no affiliation with or endorsement from those parties. The screenshots and guest designs remain subject to their respective owners’ rights. The runtime ships without game files.
