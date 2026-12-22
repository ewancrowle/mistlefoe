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
RAW=https://raw.githubusercontent.com
get $RAW/skypjack/entt/$ENTT/single_include/entt/entt.hpp entt/entt/entt.hpp
get $RAW/nlohmann/json/$JSON/single_include/nlohmann/json.hpp json/nlohmann/json.hpp
get $RAW/mackron/miniaudio/$MINIAUDIO/miniaudio.h miniaudio/miniaudio.h
get $RAW/nothings/stb/$STB/stb_truetype.h stb/stb_truetype.h
echo "third_party ready"
