# OpenBattleBlitz

Clean-room native **Windows x64** (and Linux) static recompiler and Macromedia Director 8 runtime for ***Teen Titans: Battle Blitz*** (2003, *This Is Pop* / Cartoon Network).

No Shockwave Player, no Flash/browser wrapper, no Electron, and no third-party DLLs — `OpenBattleBlitz.exe` is a single statically linked native Win32 x64 executable using Win32 GDI, WinMM `waveOut`, and dynamic XInput gamepad support.

> **Bring Your Own Assets (BYOA):** This repository contains **zero copyrighted game files, artwork, audio, Director casts, or translated game scripts**. You must supply your own copy of the original 2003 Shockwave package (`ttbattleblitz.zip`, containing `game.dcr`, `char_*.cct`, and `Dirapi.dll`).

---

## Features

- **Native Win32 x64 Player (`OpenBattleBlitz.exe`)**:
  - Single standalone PE32+ executable — imports only standard Windows OS DLLs (`KERNEL32`, `USER32`, `GDI32`, `WINMM`, `COMDLG32`, `SHELL32`, `msvcrt`).
  - Loads directly from `ttbattleblitz.zip` (or an extracted folder containing `game.dcr` + `char_*.cct` + `Dirapi.dll`) via command-line argument, auto-detection next to the `.exe`, drag-and-drop (`WM_DROPFILES`), or native file picker.
  - Pixel-accurate 600×400 Director 8 software renderer (Afterburner `XFIR`/`FGDM`/`FGDC`, 1/2/4/8/16/32-bit `BITD` PackBits + `Dirapi.dll` PE `RT_RCDATA` system palettes + `ediM` JPEG, inks `0`/`7`/`8`/`36`/`39`/`41`, Director blend math, CopyBits scaling + aliasing, 16.16 affine rotated/flipped quad rasterizer, film loops, dirty-rect updates).
  - 8-channel 44.1 kHz stereo audio mixer (`snd ` MPEG-2 Layer III decoded via `dr_mp3` with exact Director `skipSamples`/`sampleCount` trimming) driven over WinMM `waveOut`.
  - Keyboard, mouse, and dynamic **XInput** controller support (D-pad / left stick + A/X/B/Y + Start/Back).
  - Crisp integer/sharp or smooth scaling (`F2`), mute (`F5`), and borderless fullscreen (`F11` / `Alt+Enter`).
- **True Ahead-Of-Time Static Recompiler (`bb_recomp` / `bb_recomp.exe`)**:
  - Lifts all **374 scripts / 1,812 handlers / 121,909 Director 8 Lingo bytecode instructions** directly from your local `game.dcr` into standalone C++20 (`build/generated/recomp_scripts.cpp`, never committed to Git).
  - Compiles into a zero-VM native x86-64 Windows executable (`OpenBattleBlitz-static.exe`) verified bit-for-bit identical (`frame`, `rng`, and full framebuffer FNV-1a hash) to the bytecode runtime.
- **Native Linux SDL2 Player (`OpenBattleBlitz`)** and **Deterministic Headless Verifier (`bb_headless`)**.

---

## Quick Start (Windows)

1. Obtain the original 2003 Shockwave package `ttbattleblitz.zip` (for example from the Internet Archive preservation copy — SHA-1 `b41c01eeedcef3c707decef5a52ffeff7de93dd5`, containing `game.dcr`, the 11 `char_*.cct` external casts, and `Dirapi.dll`).
2. Download the latest `OpenBattleBlitz-win64.zip` from [Releases](../../releases) (or build from source below) and extract it.
3. Place `ttbattleblitz.zip` in the same folder as `OpenBattleBlitz.exe` and double-click **`OpenBattleBlitz.exe`** (or `Setup-and-Play.cmd`), or drag-and-drop `ttbattleblitz.zip` onto the window.

### Controls

| Action | Keyboard | XInput Controller |
|---|---|---|
| Move Left / Right | `←` / `→` | D-Pad / Left Stick Left / Right |
| Jump | `↑` | D-Pad / Left Stick Up |
| Block / Crouch | `↓` | D-Pad / Left Stick Down |
| Punch | `Z` | `X` or `A` |
| Kick | `X` | `B` or `Y` |
| Pause / Controls | `Esc` | `Start` / `Back` |
| Menus | Mouse click | Mouse click |
| Toggle Sharp / Smooth Scale | `F2` | — |
| Mute / Unmute Audio | `F5` | — |
| Toggle Fullscreen | `F11` or `Alt+Enter` | — |

Special combos and Titan summons (e.g., Robin's Disc Toss `↓ → Z`, Flying Kick `← ← →`, Bomb Toss `← ↓ → X`, and all Titan Summon sequences) use Director's exact sub-frame key timestamp windowing (`10..250 ms`).

---

## Building From Source

### Prerequisites (Linux / WSL2 / MSYS2)

- `g++` (C++20)
- `x86_64-w64-mingw32-g++` (`mingw-w64`) for Windows x64 builds
- `libsdl2-dev` + `pkg-config` (optional, for the native Linux SDL2 player)

### Build Targets

```bash
# Build Linux tools (bb_recomp, bb_headless), unit tests, and Windows x64 binaries
make -j$(nproc) all test

# Build the native Linux SDL2 player (build/OpenBattleBlitz)
make -j$(nproc) linux

# Build the standalone Windows x64 BYOA player + tools (build/OpenBattleBlitz.exe)
make -j$(nproc) win64

# Build a TRUE Ahead-Of-Time statically recompiled Windows x64 executable
# (lifts all 374 Lingo scripts from your local ttbattleblitz.zip into native x86-64 C++20)
make win64-static GAME_ZIP=/path/to/ttbattleblitz.zip

# Build a statically recompiled Linux headless verifier for VM vs. AOT parity checks
make headless-static GAME_ZIP=/path/to/ttbattleblitz.zip
```

> **Note:** `build/generated/recomp_scripts.cpp` is generated locally from your copy of `game.dcr` and is strictly ignored by `.gitignore`. Do not commit or redistribute generated script files or static builds containing game logic without rights to the original game.

---

## Architecture

```text
src/
├── extract/
│   ├── zip_reader.hpp/.cpp       # Clean-room ZIP parser, raw/zlib inflate, FIPS 180-4 SHA-1
│   ├── rifx.hpp/.cpp             # Afterburner (XFIR/FGDM/FGDC) & RIFX chunk container reader
│   └── director_loader.hpp/.cpp  # PE RT_RCDATA palette loader, MCsL/KEY*/CAS*/CASt, BITD/ediM,
│                                 # snd  (MP3), SCVW film loops, VWSC score, VWLB labels, Lscr
├── runtime/
│   ├── lingo_value.hpp/.cpp      # Dynamic LVal, mutable Point/Rect/List/PropList/LImage,
│   │                             # bit-exact Director MX 2004 Galois LFSR RNG (poly 0xA3000000)
│   ├── audio_mixer.hpp/.cpp      # 8-channel 44.1 kHz stereo software mixer + virtual clock
│   ├── stage.hpp/.cpp            # 150-channel Director stage, x87 66-bit pi quad math, dirty
│   │                             # update regions, inks 0/7/8/36/39/41, CopyBits & quad mapper
│   └── director_engine.hpp/.cpp  # Director 8 score player, ancestor object model, 55 opcodes,
│                                 # 54 extCalls, 23 built-in objCalls, busy-wait key/audio pacing
├── recomp/
│   └── lingo_recomp.hpp/.cpp     # AOT Lingo bytecode -> C++20 static recompiler (bb_recomp)
├── platform/
│   ├── win32_main.cpp            # Native Win32 GDI + WinMM waveOut + XInput Windows x64 player
│   ├── linux_sdl2_main.cpp       # Native Linux SDL2 player
│   └── headless_main.cpp         # Deterministic JSON scenario runner + PNG dumper + FNV-1a hash
└── third_party/
    ├── stb_image.h               # Public-domain JPEG/DEFLATE decoder (Sean Barrett)
    ├── stb_image_write.h         # Public-domain PNG writer (Sean Barrett)
    ├── dr_mp3.h                  # Public-domain MPEG-1/2 Layer III decoder (David Reid)
    └── codecs.cpp                # Single translation unit for third-party headers
tests/
└── test_runtime.cpp              # Standalone C++20 unit test suite (no game assets required)
```

---

## Verification Status

- **Unit tests (`make test`):** `103/103` passing with zero warnings (`-Wall -Wextra`) and zero game assets required.
- **Asset & script loading:** All 25 cast libraries, 1,729 bitmaps, 135/135 MP3 sounds, 91 film loops, 1,198 score frames, 46 labels, and 374 active scripts (1,812 handlers, 121,909 bytecode instructions) load cleanly.
- **Full gameplay scenario suite:** `26/26` deterministic end-to-end scenarios verified cleanly (title screen, menu walkthrough, difficulty tiers, all 10 playable fighters — Robin, Raven, Cyborg, Starfire, Beast Boy, Jinx, Mammoth, Gizmo, Cinderblock, Plasmus — Titan summons, time-up ahead/behind, walk crossover, full 2-round KO & post-match unlocks across `unlock_chain_1/2/3`, villain win, and `win_robin_vs_jinx`).
- **Cross-platform & AOT static recomp parity:** Verified bit-for-bit identical final `frame`, `rng` LFSR state, and 600×400 framebuffer FNV-1a hash across:
  1. Linux native bytecode runtime (`bb_headless`)
  2. Linux native AOT statically recompiled runtime (`bb_headless_static`, zero bytecode interpreter execution)
  3. Cross-compiled Windows PE32+ x64 executable (`bb_headless.exe` verified under Wine64)
  4. Identical SHA-256 `recomp_scripts.cpp` emitted by both Linux `bb_recomp` and Windows `bb_recomp.exe`.

---

## License & Legal Notice

OpenBattleBlitz is licensed under the **Apache License, Version 2.0** (`LICENSE`), subject to the **OpenBattleBlitz AI Attribution Addendum** (`LICENSE-ADDENDUM.md`) and attribution notices in `NOTICE`.

*Teen Titans: Battle Blitz* was developed by *This Is Pop* for Cartoon Network (2003). *Teen Titans* and all related characters and elements are trademarks of and copyright DC Comics and Cartoon Network / Warner Bros. Discovery. Macromedia Director and Shockwave are trademarks of Adobe Inc. This project is an independent clean-room preservation effort, is not affiliated with or endorsed by any of those parties, and contains no copyrighted game data.
