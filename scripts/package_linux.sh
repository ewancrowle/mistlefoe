#!/usr/bin/env bash
# Builds dist/mistlefoe (native client plus its own server) and a tarball of it.
# Needs the development files for X11, OpenGL and OpenSSL; see the README.
set -euo pipefail
cd "$(dirname "$0")/.."
./scripts/setup.sh
# The server also serves the browser version, so friends can join without the app.
# CI builds that once and sets SKIP_WEB.
[ -n "${SKIP_WEB:-}" ] || ./scripts/build_web.sh
rm -rf server/_build/prod/rel
(cd server && mix deps.get >/dev/null && MIX_ENV=prod mix release --overwrite >/dev/null)

cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build build/linux --target mistlefoe
app=dist/mistlefoe tarball=dist/Mistlefoe-Linux-$(uname -m).tar.gz
rm -rf "$app" "$tarball"
mkdir -p "$app"
cp build/linux/mistlefoe "$app/"
strip "$app/mistlefoe"
cp -R server/_build/prod/rel/mistlefoe "$app/server"
cp docs/icon.png "$app/"
./scripts/notices.sh > "$app/THIRD_PARTY_NOTICES.txt"
tar czf "$tarball" -C dist mistlefoe
echo "Built $app ($(uname -m))"
du -sh "$app" "$tarball"
