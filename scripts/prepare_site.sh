#!/usr/bin/env bash
# Makes the hosted website from a web build, pointed at the game server in fly.toml.
# usage: prepare_site.sh <web build> <output folder>
set -euo pipefail
from=$1 to=$2
app=$(sed -n 's/^app = "\(.*\)"/\1/p' "$(dirname "$0")/../fly.toml")
server="wss://$app.fly.dev/ws"
mkdir -p "$to"
cp "$from/mistlefoe.js" "$from/mistlefoe.wasm" "$to/"  # not the .gz copies: Cloudflare compresses by itself
sed "s|same-origin|$server|" "$from/index.html" > "$to/index.html"
grep -q "$server" "$to/index.html"
echo "Website in $to uses $server"
