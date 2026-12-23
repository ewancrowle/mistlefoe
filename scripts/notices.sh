#!/usr/bin/env bash
# Prints the licences of everything a packaged build contains.
# usage: notices.sh [android]   (the Android app has no server in it)
set -euo pipefail
cd "$(dirname "$0")/.."
show() { printf '\n==== %s ====\n\n' "$1"; tr -d '\r' < "$2"; }
echo "Mistlefoe includes the following third-party software."
echo "It also uses miniaudio and stb_truetype, which are in the public domain."
for lib in bgfx bimg bx; do show "$lib" "third_party/bgfx.cmake/$lib/LICENSE"; done
if [ "${1:-}" = android ]; then
  for f in EnTT nlohmann-json; do show "$f" "third_party/licenses/$f.txt"; done
  show "OkHttp, Okio, Kotlin and AndroidX" third_party/licenses/android/OkHttp.txt
else
  for f in third_party/licenses/*.txt; do show "$(basename "$f" .txt)" "$f"; done
fi
show "Jersey 10 font" client/assets/fonts/Jersey10-OFL.txt
if [ "${1:-}" != android ]; then
  for f in server/deps/*/LICENSE*; do show "$(basename "$(dirname "$f")")" "$f"; done
fi
