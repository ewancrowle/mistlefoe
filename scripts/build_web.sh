#!/usr/bin/env bash
# Builds the web client and installs it into the server's static folder.
set -euo pipefail
cd "$(dirname "$0")/.."
[ -d third_party/bgfx.cmake ] && [ -d third_party/tools ] || ./scripts/setup.sh
# Emscripten needs Python 3.10+, and macOS ships 3.9 as python3.
if [ -z "${EMSDK_PYTHON:-}" ]; then
  for py in python3 python3.14 python3.13 python3.12 /opt/homebrew/opt/python@3/bin/python3 /opt/homebrew/opt/python@3.1?/bin/python3.1?; do
    if "$py" -c 'import sys; sys.exit(sys.version_info < (3, 10))' 2>/dev/null; then
      export EMSDK_PYTHON="$(command -v "$py")"; break
    fi
  done
fi
emcmake cmake -S . -B build/web -G Ninja -DCMAKE_BUILD_TYPE="${BUILD_TYPE:-Release}" > /dev/null
cmake --build build/web --target mistlefoe
out=server/priv/static
mkdir -p "$out"
cp build/web/mistlefoe.html "$out/index.html"
cp build/web/mistlefoe.js build/web/mistlefoe.wasm "$out/"
gzip -9kf "$out/mistlefoe.js" "$out/mistlefoe.wasm"
ls -lh "$out"
