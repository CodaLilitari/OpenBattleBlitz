# Android player

[Download the signed APK](https://github.com/CodaLilitari/OpenBattleBlitz/releases/latest/download/OpenBattleBlitz-android.apk) for Android 8.0 or newer. One APK covers 64-bit ARM (`arm64-v8a`) and Intel/AMD (`x86_64`). You also need your original `ttbattleblitz.zip`.

![Android setup with both HD options on and a button to choose your ZIP](screenshots/android-setup.png)

## First run

1. Save the ZIP where the system document picker can open it. Leave the archive intact. The Android importer accepts one ZIP up to 64 MiB.
2. Open `OpenBattleBlitz-android.apk`. Android may ask you to allow installs from your browser or file manager. You can turn that permission back off after installation.
3. Start OpenBattleBlitz in landscape. If Android shows its full-screen tutorial, tap **Got it** to dismiss it. **HD picture** and **HD sound** are on by default. Turn either off for the original presentation.
4. Tap **Choose ZIP and play**. Choose your local ZIP. Setup checks the [13 required files](setup.md#which-files-count) and builds your selections on the device. You can disconnect from the network before this step.
5. For subsequent starts tap **Play**. To change the saved packs, change the switches before tapping **Play**. Use **Import another ZIP** to replace or repair the source.

The system picker grants access to the file you choose. Setup removes its temporary ZIP copy when the import finishes and stores the installed files under the application's private `files/blitz` directory. The game has no shared storage permission. Keep your original ZIP outside the app for recovery. Clearing app data or uninstalling removes the local installation. An in-place update with the same signing certificate can keep it.

## Controls

- Tap the original menus. In a fight, slide your left thumb from the direction pad's center. Press up to jump or down to block. Tap **Z** for punch and **X** for kick with your other thumb.
- Use **II** for the game's pause menu. Use **…**, Android Back or the right stick button to open quick settings. Tap the left or right half of **Volume** to adjust it. Tap **Resume** or use Back to close.
- Choose **Back to setup** twice to leave the session and change saved settings. This ends the current fight.
- A connected pad can navigate the game menus and control the fight. Turn **Touch pad** off to hide the fight buttons. A keyboard also works. See [controls](../README.md#controls).
- Switching apps stops the stage and sound while OpenBattleBlitz is in the background. Android can discard a background process. There is no mid-fight save.

### Two players

Tap **Versus** at the title or choose it in quick settings. **Local 2P** splits the controls across one landscape screen. Pick a side by tapping its banner. Each person has a direction pad, **Z**, **X** and **C** for Power. Two gamepads also work. The screen must support enough simultaneous touches for the combination you want to use. Tap the timer to open the local pause menu.

For a network game both players need the same original data. Use **Host** or **Join** over a trusted network, or connect both devices to a private desktop relay. Play continues while the online leave prompt is open. Switching apps may disconnect the room. See the [connection and controls guide](versus.md).

## Updates and verification

[Updates](updates.md) are optional and off initially. The network permission covers optional GitHub checks and online Versus. The other permission lets the player request installation of an update through Android. The system prompts before installing. You can always install a newer signed APK manually.

The application ID is `io.github.codalilitari.openbattleblitz`. The release signing certificate's SHA-256 fingerprint is

```text
e97440096b71ecc4bd6e5ca51b4fc5553b7fbde16c7176750b2c32ced7e13a2d
```

Use the Android SDK's [apksigner](https://developer.android.com/tools/apksigner) to check the signer, or run the full package check from this source tree.

```bash
apksigner verify --verbose --print-certs OpenBattleBlitz-android.apk
python3 -B tests/check_apk.py /path/to/OpenBattleBlitz-android.apk --release
```

The checker verifies the signer, launcher, permissions, exact file list, recipe, update key and [16 KB ELF load alignment](https://developer.android.com/guide/practices/page-sizes) of both libraries.

## Build an APK

Use a Linux x86-64 host with JDK 17, GNU Make, Python 3.9 or newer and the Android command-line tools. Set `ANDROID_HOME` to the SDK path. Use an external output directory without spaces.

```bash
"$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager" --install \
  "ndk;27.3.13750724" "platforms;android-34" "build-tools;34.0.0"
export NDK="$ANDROID_HOME/ndk/27.3.13750724"
OUT=$(mktemp -d)
python3 -B tools/build_android.py "$OUT" --smoke
```

This produces `player-debug.apk` and `smoke.apk` signed by one temporary key. Use a fresh emulator for each invocation. A different signing key cannot update a previous test install or the public build.

```bash
adb install -t "$OUT/player-debug.apk"
adb install -t "$OUT/smoke.apk"
pkg=io.github.codalilitari.openbattleblitz
adb shell am instrument -w "$pkg.smoke/$pkg.Smoke"
```

Look for `OBB_SMOKE_OK`. This tests the actual first-run window, both switches, touch mapping, controller state, the packaged recipe and rejection of bad or missing data. The test captures only the app's own initial view. CI launches the same test APKs on clean Android 8 (API 26) and Android 14 (API 34) emulators without any original data. Both exercise setup lettering at 35 sizes. The older runtime also catches crashes when loading a glyph from a byte buffer with a nonzero position.

For a private import and playback test, start from a clean test installation on a disposable emulator. Put your ZIP in the player’s external files directory as `local-test.zip`, then run the instrumented test with `-e localGame yes` before `-w`. It passes the chosen file directly to the result handler, checks the HD installation, captures the playing surface and settings, drives a local Versus fight, tests controller and Back actions, and relaunches in original mode. Keep the test installation and private game files off shared devices.

For the optional network test, run `"$B/bb_room_tests" "$GAME_ZIP" --mobile-host` on the machine running the Android Debug Bridge. Use the port printed by that process in place of `HOST_PORT`. On a fresh disposable emulator with the test APKs and local ZIP in place, run the following commands.

```bash
adb reverse --no-rebind tcp:26841 tcp:HOST_PORT
adb shell am instrument -w -e localGame yes -e loopbackPort 26841 "$pkg.smoke/$pkg.Smoke"
adb reverse --remove tcp:26841
```

Look for `OBB_SMOKE_OK` and `OBB_LOCAL_OK` on Android and `Mobile input verified` from the host. The test joins a local room, sends a touch power from P2 and leaves early. [Separate peer tests](verification.md#versus-checks) run complete matches.

Omit `--smoke` to produce `OpenBattleBlitz-android-unsigned.apk` for independent signing. All release signing stays outside the build. Android uses the bytecode player. Ahead-of-time recompilation remains a desktop build option.
