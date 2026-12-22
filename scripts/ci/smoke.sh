#!/usr/bin/env bash
# Starts a packaged app on a machine without Erlang or Elixir, and checks that its
# server comes up, the game connects to it, and both are gone after quitting.
# usage: smoke.sh <executable> <screenshot folder>
set -euo pipefail
exe=$1 shots=$2
mkdir -p "$shots"
! command -v erl || { echo "Erlang is installed here, so this proves nothing"; exit 1; }
"$exe" > "$shots/app.log" 2>&1 &
app=$!
finish() { cp ~/.local/share/mistlefoe/server.log ~/Library/Application\ Support/Mistlefoe/server.log "$shots/" 2>/dev/null || true; cat "$shots"/*.log; }
trap finish EXIT
wait_for() { for _ in $(seq 60); do if eval "$2"; then echo "ok: $1"; return; fi; sleep 1; done; echo "FAILED: $1"; exit 1; }
wait_for "server answers" 'curl -sf http://127.0.0.1:4000/health > /dev/null'
wait_for "browser version is served" 'curl -sf http://127.0.0.1:4000/ | grep -q canvas'
wait_for "game is connected" "lsof -nP -a -p $app -iTCP:4000 -sTCP:ESTABLISHED > /dev/null"
sleep 5
if [ "$(uname -s)" = Darwin ]; then
  screencapture -x "$shots/title.png" || true
else
  import -window root "$shots/title.png"
  xdotool mousemove 240 358 sleep 0.3 mousedown 1 sleep 0.2 mouseup 1  # Quick play
  sleep 4; xdotool keydown a sleep 1 keyup a
  sleep 1; import -window root "$shots/room.png"
fi
kill -0 $app || { echo "FAILED: the game exited early"; exit 1; }
kill $app
wait_for "game quit" "! kill -0 $app 2>/dev/null"
wait_for "server quit" '! pgrep beam.smp > /dev/null'
