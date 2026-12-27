# Optional updates

**Automatic updates start off.** You can install the original game, build both HD packs and play offline. An update request contacts the project's [GitHub Releases](https://github.com/CodaLilitari/OpenBattleBlitz/releases) over HTTPS. It does not upload your game files, directory paths, save data or replays.

## Check once

Open quick settings with **F10**, the right stick button or **…** on Android. The **Update** row shows your running version. Choose **Check now**.

| Result | What to do |
|---|---|
| Up to date | Resume play. |
| Get followed by a newer version on desktop | Choose the row a second time to download that version. If the release changed, check the new version before confirming. |
| Restart to apply | Exit normally and start the same desktop launcher again. |
| Install on Android | Android downloads the new APK during a check. Choose **Install** or **Later** at the prompt. Approve the system installation to proceed. |
| Check failed | Continue playing locally. Check your network or download a full package manually. |
| Disabled | Use the ordinary desktop player with updates enabled for this run. |

## Check automatically

Switch **Auto update** on to check now and on subsequent game starts. The player can download a newer stable version in the background. No separate background service runs. On desktop the updated program starts on the next launch. On Android the system still requires your approval. Switch it off to stop future automatic checks. A staged desktop update remains available.

Android may ask you to allow installs from OpenBattleBlitz. If you prefer to leave that disabled, download the [signed APK](android.md#updates-and-verification) manually and install over the existing copy.

## Desktop storage and rollback

The original player directory stays intact. A successful download stages the new player and its recipe in `updates/VERSION` under the [local data directory](setup.md#storage-and-repair). It leaves your installed game, generated packs, preferences and command-line tools in place. Download the complete matching archive if you also want the new tools and documentation, including the optional [Versus relay](versus.md#private-relay).

To skip both cached versions and the network, launch the executable in your original extraction directory with **`--no-update` as the first argument**.

```text
OpenBattleBlitz.exe --no-update
./OpenBattleBlitz --no-update
```

To roll back, close the player and move the unwanted version directory out of `updates`. Keep the original extraction folder and the rest of the data directory intact. If auto update was enabled, launch with `--no-update` and choose **Auto update → Turn off** before your next normal start. You can also extract a complete release to a new directory and launch with `--no-update`. Desktop builds with a different executable name, including the Windows static player, skip self-update.

## What the player verifies

The feed is `OpenBattleBlitz.updates` on the latest stable release. The player verifies the signature using a bundled RSA-3072 public key before accepting version and file metadata. The key's SHA-256 fingerprint over the DER SubjectPublicKeyInfo is `2bb5f08b1d4034df920975d1037a3c26b5646b85aef7130a17d5e5639459698b`. This key is separate from the Android package certificate.

The feed covers version, file lengths, SHA-256 hashes and the ranges and hashes of the desktop player and recipe. The updater checks the complete download before reading those two ranges. It writes only fixed filenames and checks the staged contents again before launch. A corrupt or incomplete slot is skipped. Android checks the APK length and hash before handing it to the system installer. The updater accepts strictly newer three-part release versions. A first-time download still depends on obtaining a trusted original player.

### Reproduce the release checks

From a checkout of the release tag, put all five release files in a fresh directory. Set `DIST` to that directory and `OUT` to a separate empty build directory. With the [build dependencies](../README.md#build-from-source) and [Android SDK](android.md#build-an-apk) installed, run

```bash
(cd "$DIST" && sha256sum --check --strict SHA256SUMS.txt)
python3 -B tests/check_apk.py "$DIST/OpenBattleBlitz-android.apk" --release
make -j2 BUILD_DIR="$OUT" update-tests
"$OUT/bb_update_tests" "$DIST" --release
python3 -B tools/make_feed.py "$DIST" "$OUT/unsigned"
```

The native release check verifies the production signature and reconstructs the player for the current platform in a new test folder inside `DIST`. On Windows run `bb_update_tests.exe` built with `win64-update-tests` instead. The final command regenerates the unsigned portion for comparison against the published feed. The normal automated tests use a separate temporary test key.
