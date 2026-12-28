#!/usr/bin/env bash
# This script owns one new, disposable CI emulator. Never target a physical device.
set -euo pipefail
[[ "$GITHUB_ACTIONS" == true && -n "$RUNNER_TEMP" && -c /dev/kvm ]]
export PATH="$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$ANDROID_HOME/cmdline-tools/latest/bin:$PATH"
out="$1"
api=${2:-34}
# Reuse the same APKs on the minimum and target SDKs. Separate AVDs
# and ports keep a retiring emulator away from the next test.
case "$api" in
    26) port=5556; preview=setup-preview-26.png ;;
    34) port=5554; preview=setup-preview.png ;;
    *) echo "Unsupported smoke test API $api" >&2; exit 2 ;;
esac
# Keep avdmanager and the emulator on the same configuration root even
# when the runner has its own Android user or emulator home.
export ANDROID_USER_HOME="$RUNNER_TEMP/blitz-user-$api"
export ANDROID_EMULATOR_HOME="$ANDROID_USER_HOME"
export ANDROID_AVD_HOME="$ANDROID_USER_HOME/avd"
mkdir -p "$ANDROID_AVD_HOME"
image="system-images;android-$api;default;x86_64"
sdkmanager --install "emulator" "$image"
config="$ANDROID_AVD_HOME/blitz_ci.avd"
avdmanager create avd --name blitz_ci --package "$image" --device pixel_5 --path "$config" <<<no
test -s "$config/config.ini"
if [[ ! -s "$ANDROID_AVD_HOME/blitz_ci.ini" ]]; then
    printf 'avd.ini.encoding=UTF-8\npath=%s\ntarget=android-%s\n' "$config" "$api" > "$ANDROID_AVD_HOME/blitz_ci.ini"
fi
emulator -list-avds | grep -Fx blitz_ci
if [[ ! -w /dev/kvm ]]; then sudo setfacl -m "u:$(id -un):rw" /dev/kvm; fi
export ANDROID_SERIAL="emulator-$port"
adb start-server
emulator -avd blitz_ci -port "$port" -no-audio -no-boot-anim -no-window -no-snapshot \
  -gpu swiftshader_indirect -accel on -memory 2048 -cores 2 -no-metrics >"$out/emulator-$api.log" 2>&1 &
pid=$!
cleanup() {
    if [[ "$?" != 0 ]]; then
        tail -45 "$out/emulator-$api.log" || true
        timeout 8 adb logcat -b main -b crash -d -s AndroidRuntime ActivityTaskManager DEBUG libc | tail -65 || true
    fi
    timeout 5 adb emu kill >/dev/null 2>&1 || kill "$pid" 2>/dev/null || true
}
trap cleanup EXIT
for ((i=0;i<140;i++)); do
    kill -0 "$pid"
    if timeout 3 adb get-state 2>/dev/null | grep -qx device; then break; fi
    sleep 1
done
timeout 10 adb wait-for-device
timeout 240 bash -c 'until [[ $(adb shell getprop sys.boot_completed | tr -d "\r") == 1 ]]; do sleep 2; done'
test "$(adb shell getprop ro.build.version.sdk | tr -d '\r')" = "$api"
adb shell input keyevent 82
adb install -t "$out/player-debug.apk"
adb install -t "$out/smoke.apk"
pkg=io.github.codalilitari.openbattleblitz
timeout 90 adb shell am instrument -w "$pkg.smoke/$pkg.Smoke" | tee "$out/smoke-$api.log"
grep -q 'OBB_SMOKE_OK' "$out/smoke-$api.log"
adb pull "/sdcard/Android/data/$pkg/files/setup-preview.png" "$out/$preview"
