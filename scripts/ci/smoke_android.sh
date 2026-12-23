#!/usr/bin/env bash
# Installs the app on a running emulator, and checks that it draws, and survives
# being turned, hidden and reopened.
# usage: smoke_android.sh <apk> <screenshot folder>
set -euo pipefail
apk=$1 shots=$2 app=game.mistlefoe
mkdir -p "$shots"
trap 'adb logcat -d > "$shots/logcat.txt"' EXIT
fail() { echo "FAILED: $1"; exit 1; }
adb install -r "$apk"
adb logcat -c
adb shell am start -W -n $app/.MainActivity
pid=
for _ in $(seq 30); do pid=$(adb shell pidof $app || true); [ -n "$pid" ] && break; sleep 1; done
[ -n "$pid" ] || fail "the app did not start"

# A screenshot of one flat colour compresses to almost nothing.
drawn() {
  for _ in $(seq 30); do
    adb exec-out screencap -p > "$shots/$1.png"
    [ "$(wc -c < "$shots/$1.png")" -gt 60000 ] && { echo "ok: $1"; return; }
    sleep 2
  done
  fail "$1 is blank"
}
same() { [ "$(adb shell pidof $app || true)" = "$pid" ] || fail "the app quit: $1"; echo "ok: still running after $1"; }
sleep 10
drawn title
adb shell settings put system accelerometer_rotation 0
adb shell settings put system user_rotation 1
sleep 5
drawn sideways
same "turning"
adb shell input keyevent KEYCODE_HOME
sleep 5
same "being hidden"
adb shell am start -W -n $app/.MainActivity
sleep 5
drawn reopened
same "being reopened"
adb shell dumpsys activity activities | grep -q "ResumedActivity.*$app" || fail "the app is not in front"
