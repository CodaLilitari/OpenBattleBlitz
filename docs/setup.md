# First-run setup

The Windows, Linux and [Android](android.md) players can install the original game and build two optional HD packs on your device. Keep the whole player distribution together. You supply the game once. The installer works offline and leaves your source untouched.

![Setup with an example archive name and both HD options selected](screenshots/setup.png)

## Install and play on desktop

1. Open `OpenBattleBlitz.exe` or `./OpenBattleBlitz` with no arguments. A fresh installation starts with both enhancements on.
2. Browse to the ZIP or the main movie (`game.dcr` or `battleblitz.dcr`). You can also drop one file or a game folder into the window, or paste its path. Setup can fill in the path automatically if it finds `ttbattleblitz.zip`, `game.dcr` or `battleblitz.dcr` nearby.
3. Select **HD picture** for Ink 2× and the new scoreboard. Select **HD sound** for all 135 sounds at 44.1 kHz. Choose either, both or neither.
4. Choose **Set up and play**. The player verifies the files before opening the game. On subsequent launches it goes straight to play.

Use **Tab** to move between controls, **Space** to change a switch and **Esc** to cancel. During setup, cancellation discards the new files at the next step. The final save completes once it begins. **Setup-and-Play.cmd** on Windows or `./OpenBattleBlitz --setup` on Linux reopens the window. Both executables also accept `--setup SOURCE` to prefill the input. Changing an option saves it for future starts. The F3 and F4 shortcuts during play affect the current session only.

### Linux

Use the x86-64 tarball on Ubuntu 24.04 or a compatible distribution. On Ubuntu 24.04 the runtime packages are `libsdl2-2.0-0`, `libgtk-3-0t64`, `libcurl4t64` and `libssl3t64`. Extract the tarball to a location where you can run programs.

```bash
tar -xzf OpenBattleBlitz-linux-x64.tar.gz
cd OpenBattleBlitz-linux-x64
./OpenBattleBlitz
```

### Android

Install the [APK](android.md), then choose the original ZIP with the system document picker. Android accepts a ZIP up to 64 MiB. Change either switch on the launch screen and tap **Play** to save the new selection.

### Which files count?

The reference `ttbattleblitz.zip` has SHA-1 `b41c01eeedcef3c707decef5a52ffeff7de93dd5`. Repacked ZIPs and extracted directories work too. Setup compares **each required file** against the reference list in `src/extract/director_loader.cpp`. Folder layout and filename case can differ. Each required name must occur once.

- `game.dcr` and `Dirapi.dll`. The archived English name `battleblitz.dcr` is also accepted. Include only one of the two names. The DLL supplies palette data and is never launched by setup.
- Eleven `char_*.cct` casts for Beast Boy, Cinderblock, Cyborg, Gizmo, Jinx, Mammoth, Plasmus, Raven, Robin, Starfire and shared resources.

Setup writes only those 13 fixed names, storing the movie as `game.dcr`. The movie alone cannot replace the eleven casts and palette data. [Identify your edition offline](editions.md#identify-a-local-copy-offline) if you have a different package. Other archive entries, including the original executable, stay out of the installation. The desktop loader accepts ZIP entries stored verbatim or deflated. It limits the container to 512 MiB and the recognized game data to 128 MiB.

For mods, launch the player with an explicit game path. Direct launches bypass setup and saved pack choices. See [custom graphics and sounds](enhancements.md). To inspect the original file set, use `bb_headless GAME --check-data --require-reference`.

## Storage and repair

| Platform | Default local directory |
|---|---|
| Windows | `%LOCALAPPDATA%\OpenBattleBlitz\data` |
| Linux | `$XDG_DATA_HOME/OpenBattleBlitz` or `~/.local/share/OpenBattleBlitz` |
| Android | App-private `files/blitz` |

On desktop, set `OBB_HOME` to a dedicated writable directory to keep the installation on another drive. Put it outside the source game folder and the project checkout. A typical install with both packs takes about 24 MiB. Keep all of it private.

Quick settings store the volume, filter, side panels and update preference in `player.cfg`. [Automatic updates](updates.md) start off.

The small `active.txt` record selects the installed originals, optional packs and switches. All selected components are checked on launch. Setup reuses valid components, builds replacements in new folders and changes the active record only after checking the completed files. It never changes an existing pack in place. Turning an option off keeps its files available for later.

- **Missing or different original** — point setup to a complete, unmodified game. There is no download step.
- **Damaged optional pack** — reopen setup. Leave the affected option on to rebuild it from the installed originals, or turn it off to play without that pack.
- **Missing or wrong `hd-v1.obr`** — restore the `recipes` folder from the same distribution. You can still install the original game and picture pack.
- **Interrupted setup** — run setup again. A previous working selection remains active until the replacement commits. Interrupted or superseded folders can remain in the local directory. Keep the folders named in `active.txt`. To start over, point `OBB_HOME` to a fresh directory.

## Console setup

On Windows, run these commands from the extracted player directory in Command Prompt. Change the paths to suit your installation.

```bat
set "OBB_HOME=D:\Games\OpenBattleBlitz-Data"
bb_setup.exe install "D:\Games\ttbattleblitz.zip" "%OBB_HOME%" --hd
bb_setup.exe check "%OBB_HOME%"
OpenBattleBlitz.exe
```

On Linux, the equivalent commands are

```bash
export OBB_HOME="$HOME/Games/OpenBattleBlitz-Data"
./bb_setup install ~/Games/ttbattleblitz.zip "$OBB_HOME" --hd
./bb_setup check "$OBB_HOME"
./OpenBattleBlitz
```

For the **installer**, `--picture` and `--sound` select individual packs, `--hd` selects both and `--original` turns both off. With no selection flags, install keeps the existing choice or enables both for a fresh installation. For the **player**, `OpenBattleBlitz GAME --hd` retains its original meaning of the whole-frame Ink filter alone. No Python or model installation is needed to play or build either pack.

## How the recipe works

**Picture.** Setup reads the original score and clock members in cast 3. It draws 20 geometric numerals at twice their original dimensions, sampling each output pixel at 16 positions. Ink 2× handles the rest of the frame. The original stage still governs input and game behavior. This is a targeted scoreboard replacement and a display filter. Character art and backgrounds retain their original source resolution.

**Sound.** The bundled `recipes/hd-v1.obr` is a 4,532,505-byte recipe. It works with the specific 13-file game identity `3e7c90520298a32c458860a784ac9a7a9d752367`. Its SHA-256 is `da260f406fb6b1e1a832f85270c7d0f534c19f525501ee8859ff2b2d1dedd4d0`.

- For each of **128 effects, voices and ambience tracks**, setup decodes the original playable samples and predicts a 2× band-limited signal. A sample and its predecessor determine where to read two corrections. The recipe stores those corrections by group, with the two byte planes compressed together. The source supplies both the base signal and the order in which corrections belong. The offline masters retained the original band and used FlashSR to estimate upper-band detail. The extra signal was filtered above 7.85 kHz and limited to 11.5% of the base RMS. That detail is an estimate.
- For the **seven music loops**, each recipe body contains only 48 bytes of dither parameters. Every musical sample comes from the local cast. Setup uses periodic interpolation at loop boundaries, checks intersample peaks, limits where needed and dithers to 16 bits. There are no music samples or music correction streams in the recipe.
- The decoder verifies the input and output fingerprints of every sound. The result covers all 8,713,788 playable frames at 44.1 kHz. The player reads these ordinary local WAVs through the same [pack loader](enhancements.md) as custom replacements.

The recipe format begins with `OBBHD1\r\n` and 135 ordered records. Each record uses little-endian cast and member IDs (16 bits each), output frame count (32 bits), two 20-byte SHA-1 fingerprints of decoded source PCM and finished WAV, body length (32 bits), then that many bytes. The seven loop records use three little-endian 128-bit values for two PCG64 positions and a stream increment.

The maintainer utility `tools/author_recipe.py RAW CATALOGUE MASTERS NEW_OUTPUT` encodes an existing private master set using NumPy and SciPy. `RAW` is concatenated signed 16-bit little-endian playable mono PCM. The tab-separated sound rows are `s`, cast, member, rate, full sample count, loop flag, playable byte length, byte offset and name. `MASTERS` contains the corresponding private `CAST-MEMBER.wav` files. The utility writes the binary recipe and filter constants. The offline mastering step and its inputs are separate from the public build. Players reproduce the tested packs from their originals and the published recipe.

## Verification

From the source tree, after building `bb_setup` and its adjacent recipe, run the following in a terminal. Use `bb_setup.exe` on Windows.

```bash
python3 -B tests/test_setup.py "$OUT/bb_setup"
python3 -B tests/test_setup.py "$OUT/bb_setup" --source "$GAME_ZIP"
```

The first command checks the complete recipe layout and rejects absent, ambiguous and incomplete input without needing game data. The second uses temporary directories for a private round trip. It covers repacks, changed bytes, missing and damaged recipes, activation and repair, Unicode paths, both switches, duplicate prevention, all three scoreboard scales and the final pack fingerprints.

| Pack | Entries | SHA-256 from `tools/run_replays.py` |
|---|---:|---|
| Scoreboard 2× | 20 | `78ebfe2f768172c94e8e13d1fa18a02bc3933790ed505ad7b3a8d9aeceace1b8` |
| Sound | 135 | `2dace8355f14f12bd97912311e071aa36cfdfb9f18c80b7b294aa08e8a1213f9` |

The native window tests exercise the actual controls. On Linux run `make BUILD_DIR="$OUT" gtk-tests` followed by `xvfb-run -a "$OUT/bb_setup_tests" NEW_ROOT`. On Windows, build `win64-setup-tests` from the cross-compilation environment, then run `bb_setup_tests.exe NEW_ROOT`. Append the game path on Linux or `PREVIEW.png GAME` on Windows to test an interrupted installation, rollback and a complete retry. Use fresh paths for each run.

Windows and Linux both reproduced all 135 private master WAVs byte for byte and all 20 decoded reference numeral images pixel for pixel. The PNG encoding differs from the earlier Python generator. The [replay evidence](verification.md) distinguishes comparisons to the original player from comparisons between builds of this port.
