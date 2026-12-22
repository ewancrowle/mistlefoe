#!/usr/bin/env bash
# Builds dist/Mistlefoe.app (native client plus its own server) and a zip of it.
set -euo pipefail
cd "$(dirname "$0")/.."

./scripts/setup.sh
# The server also serves the browser version, so friends can join without the app.
# CI builds that once and sets SKIP_WEB.
[ -n "${SKIP_WEB:-}" ] || ./scripts/build_web.sh
rm -rf server/_build/prod/rel
(cd server && mix deps.get >/dev/null && MIX_ENV=prod mix release --overwrite >/dev/null)

app=dist/Mistlefoe.app
zip=dist/Mistlefoe-macOS-$(uname -m).zip
rm -rf "$app" "$zip" build/macos/Mistlefoe.app
cmake -S . -B build/macos -G Ninja -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build build/macos --target mistlefoe
mkdir -p dist
cp -R build/macos/Mistlefoe.app "$app"
res="$app/Contents/Resources"
mkdir -p "$res"
cp -R server/_build/prod/rel/mistlefoe "$res/server"
rm -f "$res"/server/erts-*/bin/start  # unused by releases, and names the build machine's Erlang

./scripts/notices.sh > "$res/THIRD_PARTY_NOTICES.txt"

iconset=build/macos/AppIcon.iconset
mkdir -p "$iconset"
python3 scripts/make_icon.py build/macos/icon.png
for s in 16 32 128 256 512; do
  sips -z $s $s build/macos/icon.png --out "$iconset/icon_${s}x$s.png" > /dev/null
  sips -z $((s * 2)) $((s * 2)) build/macos/icon.png --out "$iconset/icon_${s}x$s@2x.png" > /dev/null
done
iconutil -c icns "$iconset" -o "$res/AppIcon.icns"

# Copy in any non-system library the Erlang runtime links to (OpenSSL from
# Homebrew, typically), so the app runs without Homebrew.
machos() { find "$app" -type f -print0 | xargs -0 file | grep 'Mach-O' | cut -d: -f1 | grep -v ' (for architecture' ; }
for pass in 1 2 3; do
  for bin in $(machos | tr ' ' '?'); do
    for dep in $(otool -L "$bin" | awk 'NR>1 {print $1}' | grep -E '^/(opt|usr/local)/' || true); do
      name=$(basename "$dep")
      dir=$(dirname "$bin")
      [ -f "$dir/$name" ] || { cp "$dep" "$dir/$name"; chmod u+w "$dir/$name"; install_name_tool -id "@loader_path/$name" "$dir/$name" 2>/dev/null; }
      chmod u+w "$bin"
      [ "$(basename "$bin")" = "$name" ] || install_name_tool -change "$dep" "@loader_path/$name" "$bin" 2>/dev/null
    done
  done
done

# The app needs at least the newest macOS that any bundled binary was built for.
min=$(for bin in $(machos | tr ' ' '?'); do otool -l "$bin" | awk '/minos/ {print $2}'; done | sort -t. -k1,1n -k2,2n | tail -1)
/usr/libexec/PlistBuddy -c "Set :LSMinimumSystemVersion $min" "$app/Contents/Info.plist"

# Ad-hoc signature: enough to run here. Set SIGN_ID for a Developer ID.
for bin in $(machos | tr ' ' '?'); do codesign --force --sign "${SIGN_ID:--}" $bin 2>/dev/null; done
codesign --force --sign "${SIGN_ID:--}" "$app"
codesign --verify --deep --strict "$app"
ditto -c -k --keepParent "$app" "$zip"
echo "Built $app (macOS $min or later, $(uname -m))"
du -sh "$app" "$zip"
