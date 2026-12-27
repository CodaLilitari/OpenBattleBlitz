# Optional graphics and sound

Use [first-run setup](setup.md) to choose a default picture and sound. Both start on for fresh installs. You can turn either off or change your choice later. For a direct launch without a texture pack, **F3** switches to a 1200×800 view called **Ink 2×**. It follows diagonal edges across the finished frame, while keeping flat colors and straight lines sharp. **F2** switches the last scaling step between sharp and smooth. Try a window with a 1200×800 image area to see a 2× pack at its native size.

| Option | Result |
|---|---|
| `--hd` | Start with Ink 2×. Only the game files are required. |
| `--textures DIR` | Start with the PNG pack in `DIR`. F3 switches between the pack and the original stage. |
| `--sounds DIR` | Start with the WAV pack in `DIR`. F4 switches between packed and original samples. F5 mutes both. |

Use the options together or separately. The window title shows the current settings. They last for the session. The player keeps the 600×400 stage for all gameplay, including sprite hits, mouse targets, script coordinates and replay hashes.

## Wide screens and animation

On a wide screen the player centers the 3:2 stage. The extra space can show the skyline or plain black. Switch with **F6** on desktop or **Side panels** in quick settings. The margins have no game hit targets. Tall screens get black bars above and below.

The reference package has no separate video tracks to convert. The movie uses Director sprites and 91 FilmLoop cast members. Ink 2× processes each composed frame, including the animated parts. The runtime still advances the original sprite timeline. See [the animation check](verification.md#animation-and-platform-checks).

## Try the score and timer pack

Setup can build this pack automatically. For a separate copy, use `bb_setup digits` with your original ZIP, `game.dcr` or folder. It verifies the game, reads each cast member's name and dimensions and draws the numerals using the geometry in `src/setup/picture_recipe.cpp`. Choose a new destination outside the checkout. The last argument selects 2×, 3× or 4×. Omitting it gives 2×.

From the Windows player directory in Command Prompt, run

```bat
bb_setup.exe digits ttbattleblitz.zip ..\blitz-digits 2
bb_headless.exe ttbattleblitz.zip --check-data --require-reference --textures ..\blitz-digits
OpenBattleBlitz.exe ttbattleblitz.zip --textures ..\blitz-digits
```

On Linux, set `B` to your build directory and `GAME_ZIP` to the package path. Then run

```bash
"$B/bb_setup" digits "$GAME_ZIP" ../blitz-digits 2
"$B/bb_headless" "$GAME_ZIP" --check-data --require-reference --textures ../blitz-digits
"$B/OpenBattleBlitz" "$GAME_ZIP" --textures ../blitz-digits
```

The previous Python entry point now delegates to the native tool. Use `python3 tools/make_hd_digits.py ../blitz-digits --source "$GAME_ZIP" --tool "$B/bb_setup"`.

Start a fight to see the new digits. Other artwork still comes from your package. The runtime can replace individual cast bitmaps, including frames of a film loop. It does not synthesize new animation frames or change any moves.

## Find a cast member

Use `bb_headless <package> --list-assets` to print a tab-separated inventory. The first line gives the content SHA-1 of the 13 required game files. Use that value in your manifest. The tracker identifies the original ZIP separately. Repacking the same game files leaves the content identity unchanged.

The reference game has 1,729 bitmap and 135 sound members. Use the numeric `cast` and `member` columns to identify each item. Names can repeat. A pack may replace just one member. Every listed file must load successfully before the pack takes effect. Unlisted members keep their original data.

Use a plain ASCII manifest with one space between numbers. The first line is the header. Following lines may be blank or start with `#`. List each pair only once. Place the manifest and its files directly in the named directory. Use regular files and no paths in the manifest. Each manifest is limited to 1 MiB.

### Texture layout

For example, to replace just the score zero, create `textures.txt` with

```text
OBB-TEXTURES-1 3e7c90520298a32c458860a784ac9a7a9d752367 2
3 10
```

Place a 16×34 image called `3-10.png` beside it. Member 10 of cast 3 is 8×17. Multiply the inventory width and height by the last number in the header, which must be 2, 3 or 4 for the entire pack.

- Supply 8-bit RGB to inherit the original member's matte or transparent color mask. Use ordinary RGB without a transparency key in the PNG.
- Supply 8-bit RGBA with straight alpha to paint your own edge. An alpha value of 0 reveals the layers below. Use this format for antialiased outlines. The sprite's ink, blend, transform and clipping still apply. Keep the outline near the original silhouette because hit testing uses the old mask.
- The original and enhanced layers are composed in score order. At 2×, Ink smooths areas outside replacement rectangles. At 3× and 4×, uncovered areas use integer pixel replication.
- A PNG can occupy up to 64 MiB on disk and 16,777,216 pixels, with each dimension at most 16,384. Decoded replacements share a 1 GiB limit. Small packs save memory and render time.

### Sound layout

For the first summon effect, create `sounds.txt` with

```text
OBB-SOUNDS-1 3e7c90520298a32c458860a784ac9a7a9d752367
8 1
```

Place `8-1.wav` beside it. This member requires exactly 95,232 frames of 44,100 Hz, mono, signed 16-bit little-endian PCM in a RIFF WAVE file. A WAV for another member needs the exact `frames44100` count from the inventory. The player accepts replacements for 22,050 Hz source sounds. The pack limit is 128 MiB of decoded samples.

The frame count already accounts for the playable loop boundary. Keep leading silence, attack timing, relative levels and the seam of each loop. The player keeps the original member, busy state, loop timing and channel volume curve. Switching a playing replacement with F4 crossfades over 220 output frames, about 5 ms, at its current position. A sound that is already playing continues to advance while muted.

When a replacement overlaps other voices, their sum can clip even if each file has headroom. In the enhanced mix, the player previews 64 output frames of the current voices on temporary cursors. It briefly reduces peaks above 28,000 in the 16-bit mix and smoothly restores gain. The 1.37 dB margin leaves room for peaks between samples. Playback timing stays the same. An isolated replacement plays at the selected channel volume. F4 fades out this protection as it restores the original mix. This is a sample peak limit. Reconstructed peaks can still depend on the material and the output device.

Keep packs made from the original game private. The player package includes a scoreboard generator and a [source-dependent audio recipe](setup.md#how-the-recipe-works). It leaves the extracted game, finished sounds and model weights out.

## Check a pack

Add the same options to `bb_headless`. Use `--check-data` for a load test. With the recordings from the [verification guide](verification.md), try a frame from the bus fight in a fresh output directory.

```bash
PICTURES=$(mktemp -d)
"$B/bb_headless" "$GAME_ZIP" --scenario "$SCENARIOS/win_robin_vs_jinx.json" \
    --textures ../blitz-digits --ticks 933 --dump 933 --out "$PICTURES"
```

`--dump` saves the selected picture before window scaling. `--trace-json` and `--compare-frames` always inspect the original game stage. A matching trace can catch a change in gameplay. Check the enhanced image separately for misaligned artwork or transparency errors.

`--sounds` also runs the audio mixer in memory, with 1,470 stereo frames per game tick. `--mix-audio` does the same with the original samples. Neither command requires a sound device. `tools/run_replays.py` accepts `--textures`, `--sounds` and `--mix-audio`. Its `runs.jsonl` records the pack counts and SHA-256 values, plus the mixed sample hash and nonzero sample count when applicable. A pack digest covers the raw manifest bytes followed by the binary SHA-256 of each named file in manifest order. The sample hash is for comparing runs of this player. The controlled original-player traces had audio disabled.
