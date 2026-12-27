#!/usr/bin/env bash
# This script owns one new, disposable CI emulator. Never target a physical device.
set -euo pipefail
[[ "$GITHUB_ACTIONS" == true && -n "$RUNNER_TEMP" && -c /dev/kvm ]]
export PATH="$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$ANDROID_HOME/cmdline-tools/latest/bin:$PATH"
out="$1"
image='system-images;android-34;default;x86_64'
sdkmanager --install "emulator" "$image"
echo no | avdmanager create avd --name blitz_ci --package "$image" --device pixel_5
if [[ ! -w /dev/kvm ]]; then sudo setfacl -m "u:$(id -un):rw" /dev/kvm; fi
export ANDROID_SERIAL=emulator-5554
adb start-server
emulator -avd blitz_ci -port 5554 -no-audio -no-boot-anim -no-window -no-snapshot \
  -gpu swiftshader_indirect -accel on -memory 2048 -cores 2 -no-metrics >"$out/emulator.log" 2>&1 &
pid=$!
cleanup() {
    if [[ "$?" != 0 ]]; then
        tail -45 "$out/emulator.log" || true
        timeout 8 adb logcat -d -s AndroidRuntime ActivityTaskManager | tail -65 || true
    fi
    timeout 5 adb emu kill >/dev/null 2>&1 || kill "$pid" 2>/dev/null || true
}
trap cleanup EXIT
timeout 140 adb wait-for-device
timeout 240 bash -c 'until [[ $(adb shell getprop sys.boot_completed | tr -d "\r") == 1 ]]; do sleep 2; done'
adb shell input keyevent 82
adb install -t "$out/player-debug.apk"
adb install -t "$out/smoke.apk"
pkg=io.github.codalilitari.openbattleblitz
timeout 90 adb shell am instrument -w "$pkg.smoke/$pkg.Smoke" | tee "$out/smoke.log"
grep -q 'OBB_SMOKE_OK' "$out/smoke.log"
adb pull "/sdcard/Android/data/$pkg/files/setup-preview.png" "$out/setup-preview.png"
