#!/usr/bin/env bash
# Fetches pinned third-party sources and the host shader compiler into third_party/.
set -euo pipefail
cd "$(dirname "$0")/.."
BGFX=v1.178.9699-627 ENTT=v4.0.0 JSON=v3.12.0 MINIAUDIO=0.11.25 STB=master
mkdir -p third_party && cd third_party
get() { [ -s "$2" ] || { mkdir -p "$(dirname "$2")"; echo "fetch $2"; curl -sfL -o "$2.tmp" "$1"; mv "$2.tmp" "$2"; }; }
REL=https://github.com/bkaradzic/bgfx.cmake/releases/download/$BGFX
if [ ! -d bgfx.cmake ]; then
  echo "fetch bgfx.cmake"; mkdir -p .x
  curl -sfL "$REL/bgfx.cmake.$BGFX.tar.gz" | tar xz -C .x
  mv .x/bgfx.cmake bgfx.cmake; rmdir .x
fi
if [ ! -d tools ]; then
  case "$(uname -s)" in Darwin) os=macos;; Linux) os=linux;; *) os=windows;; esac
  echo "fetch shaderc ($os)"; mkdir -p tools
  curl -sfL "$REL/bgfx.cmake.binary.$os.$BGFX.tar.gz" | tar xz -C tools; chmod +x tools/bgfx.cmake/bin/*
fi
# The prebuilt shader compiler needs a very recent glibc on Linux, and Apple silicon on a Mac.
if ! tools/bgfx.cmake/bin/shaderc --version 2>&1 | grep -q "shader compiler"; then
  echo "build shaderc (the prebuilt one does not run here)"
  cmake -S bgfx.cmake -B .shaderc -DCMAKE_BUILD_TYPE=Release -DBGFX_BUILD_TOOLS=ON -DBGFX_BUILD_EXAMPLES=OFF -DBGFX_INSTALL=OFF -DBGFX_WITH_WAYLAND=OFF > /dev/null
  cmake --build .shaderc --target shaderc --parallel "$(getconf _NPROCESSORS_ONLN)" > /dev/null
  cp "$(find .shaderc -type f -name shaderc -perm -u+x | head -1)" tools/bgfx.cmake/bin/shaderc
  rm -rf .shaderc
fi
RAW=https://raw.githubusercontent.com
get $RAW/skypjack/entt/$ENTT/single_include/entt/entt.hpp entt/entt/entt.hpp
get $RAW/nlohmann/json/$JSON/single_include/nlohmann/json.hpp json/nlohmann/json.hpp
get $RAW/mackron/miniaudio/$MINIAUDIO/miniaudio.h miniaudio/miniaudio.h
get $RAW/nothings/stb/$STB/stb_truetype.h stb/stb_truetype.h
if [ "$(uname -s)" = Linux ]; then
  # Window and WebSocket libraries; macOS and Windows have their own built in.
  SDL=3.4.22 IXWS=v13.0.0
  unpack() { [ -d "$2" ] || { echo "fetch $2"; mkdir -p "$2.x"; curl -sfL "$1" | tar xz -C "$2.x" --strip-components=1; mv "$2.x" "$2"; }; }
  unpack https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL3-$SDL.tar.gz SDL3
  unpack https://github.com/machinezone/IXWebSocket/archive/refs/tags/$IXWS.tar.gz IXWebSocket
  mkdir -p licenses
  cp SDL3/LICENSE.txt licenses/SDL3.txt
  cp IXWebSocket/LICENSE.txt licenses/IXWebSocket.txt
fi
# Licence texts that packaged builds have to carry (scripts/notices.sh).
get $RAW/skypjack/entt/$ENTT/LICENSE licenses/EnTT.txt
get $RAW/nlohmann/json/$JSON/LICENSE.MIT licenses/nlohmann-json.txt
get $RAW/erlang/otp/OTP-29.2.1/LICENSE.txt licenses/Erlang-OTP.txt
get $RAW/elixir-lang/elixir/v1.20.5/LICENSE licenses/Elixir.txt
get $RAW/openssl/openssl/master/LICENSE.txt licenses/OpenSSL.txt
get $RAW/square/okhttp/parent-5.5.1/LICENSE.txt licenses/android/OkHttp.txt
echo "third_party ready"
