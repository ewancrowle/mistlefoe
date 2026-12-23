<div align="center">

<img src="docs/icon.png" width="96" alt="">

# Mistlefoe

**Online prop hunt in a Christmas village.**<br>
Become a barrel. Honk at the seekers. Try not to get snowballed.

![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![bgfx](https://img.shields.io/badge/renderer-bgfx-8B2F3A)
![EnTT](https://img.shields.io/badge/ECS-EnTT-2F6B4F)
![Elixir](https://img.shields.io/badge/server-Elixir-4B275F?logo=elixir&logoColor=white)
![Web](https://img.shields.io/badge/web-WebGL2-C47F1C?logo=webassembly&logoColor=white)
![macOS](https://img.shields.io/badge/macOS-Metal-333333?logo=apple&logoColor=white)
![Windows](https://img.shields.io/badge/Windows-Direct3D%2011-0078D4)
![Linux](https://img.shields.io/badge/Linux-OpenGL%20ES%203-E0A020?logo=linux&logoColor=white)
![Android](https://img.shields.io/badge/Android-OpenGL%20ES%203-2F8A5B?logo=android&logoColor=white)<br>
[![CI](https://github.com/ewancrowle/mistlefoe/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/ewancrowle/mistlefoe/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/ewancrowle/mistlefoe?color=2F6B4F)](https://github.com/ewancrowle/mistlefoe/releases/latest)

✨ **The game was one-shot by Claude Opus 5.6** ✨<br>
<sub>One prompt and three reference images.<br>
Visual reference: <a href="https://www.youtube.com/watch?v=sQf1z8dFcao">this video</a> by <a href="https://www.youtube.com/@eduardoschildt">Eduardo Schildt</a>.</sub>

<img src="docs/title.jpg" width="100%" alt="Title screen over the village square, with a decorated tree and market stalls">

**[▶ Play in your browser](https://mistlefoe.pages.dev)**

[Features](#features) · [Download](#download) · [Build it](#build-it) · [How to play](#how-to-play) · [Under the hood](#under-the-hood)

</div>

## Features

| Feature | What you get |
| --- | --- |
| 🎨 **3D pixel art** | Angled 3/4 camera, outlines after three.js `RenderPixelatedPass`, golden hour fading to night |
| 🏘️ **Built in code** | Every building, prop and player is modelled programmatically; sounds and carols are synthesised |
| 🎭 **23 disguises** | Barrels, snowmen, nutcrackers, lampposts and more |
| 🔔 **6 taunts** | Earn coins, with more for taunting close to a seeker |
| 🛠️ **8 upgrades** | Radar, freeze and cocoa for seekers; stun, decoy and dash for hiders |
| 📱 **Phones and tablets** | Touch controls and menus of their own, upright or sideways, in the browser or the Android app, which also takes a controller |
| 🌐 **Multiplayer** | Public and private rooms, invite codes, chat (off on the public website), and bots to fill empty places |

<table>
  <tr>
    <td width="50%"><img src="docs/hiding.jpg" alt="A player disguised as a barrel"><br><p align="center"><sub><b>Blend in</b>: one of these barrels is a player</sub></p></td>
    <td width="50%"><img src="docs/radar.jpg" alt="Radar rings around nearby hiders"><br><p align="center"><sub><b>Seek</b>: radar rings show who is close</sub></p></td>
  </tr>
  <tr>
    <td><img src="docs/night.jpg" alt="The village at night with lit windows"><br><p align="center"><sub><b>Nightfall</b>: the hunt ends after dark</sub></p></td>
    <td><img src="docs/upgrades.jpg" alt="The upgrade shop"><br><p align="center"><sub><b>Upgrade</b>: spend the coins you earn</sub></p></td>
  </tr>
  <tr>
    <td><img src="docs/barn.jpg" alt="A red barn among snowy pines"><br><p align="center"><sub><b>The barn</b></sub></p></td>
    <td><img src="docs/pond.jpg" alt="A frozen pond with snowmen"><br><p align="center"><sub><b>The frozen pond</b></sub></p></td>
  </tr>
</table>

## Download

Get the [latest release](https://github.com/ewancrowle/mistlefoe/releases/latest). Start it and choose **Quick play**.
The desktop apps have their own copy of the server, so there is nothing else to install. The Android app
plays on the public servers, with everyone on [the website](https://mistlefoe.pages.dev).

| System | File | First start |
| --- | --- | --- |
| Windows 10 and 11 | `Mistlefoe-<version>-Windows-x86_64.zip` | Extract it all, run `Mistlefoe.exe`. If SmartScreen stops it: **More info**, **Run anyway** |
| macOS 15+, Apple silicon | `Mistlefoe-<version>-macOS-arm64.zip` | Open it once, then allow it in **System Settings**, **Privacy & Security** |
| macOS 15+, Intel | `Mistlefoe-<version>-macOS-x86_64.zip` | The same |
| Linux | `Mistlefoe-<version>-Linux-x86_64.tar.gz` | Extract it, run `./mistlefoe`. Needs glibc 2.35, OpenSSL 3, and X11 or XWayland |
| Android 8+ | `Mistlefoe-<version>-Android.apk` | Open the file, and allow installing unknown apps when asked |

The warnings appear because the apps are not signed with a paid developer certificate.

### Playing together

| What | Windows and macOS | Linux |
| --- | --- | --- |
| Host for people on your network | **Let Others on My Network Join** in the menu | `./mistlefoe --lan` |
| Use another server | **Connect to Server…** in the menu | `./mistlefoe --server ADDRESS` |

When hosting, the Invite button copies a link that works in a browser, so friends don't need the app.
To play the desktop app on the public servers, use the address `wss://mistlefoe.fly.dev/ws`.
To host your own, run `server/bin/mistlefoe start` from the Linux download. [HOSTING.md](HOSTING.md) covers the public setup.

## Build it

The browser version and its server need CMake, Ninja, Emscripten, Python 3.10+ and Elixir
(`brew install cmake ninja emscripten elixir`).

```sh
./scripts/setup.sh        # fetch pinned dependencies into third_party/
./scripts/build_web.sh    # build the client into server/priv/static
cd server
mix deps.get
mix run --no-halt         # http://localhost:4000
```

`PORT` sets the port, `BIND` the address to listen on, and `DATA_DIR` where player profiles are kept.
Add `?room=CODE` to the URL to join a room directly, or `?server=wss://...` to use a different server.

### Desktop apps

| System | Command | Player data |
| --- | --- | --- |
| macOS | `./scripts/package_macos.sh` | `~/Library/Application Support/Mistlefoe` |
| Windows | `scripts\package_windows.ps1` | `%LOCALAPPDATA%\Mistlefoe` |
| Linux | `./scripts/package_linux.sh` | `~/.local/share/mistlefoe` |

Each builds for the machine it runs on and leaves the result in `dist/`. Windows needs Visual Studio with
C++, and the browser version already built in `server/priv/static`. Linux needs the packages listed in
[ci.yml](.github/workflows/ci.yml).

On macOS, `SIGN_ID="Developer ID Application: ..."` signs the app for other Macs. Notarizing it is up to you.

### Android app

`./scripts/package_android.sh` leaves an APK for phones, tablets and Chromebooks in `dist/`. It needs a JDK and the
Android SDK (`ANDROID_HOME`), and builds from `client/android`, which Android Studio can also open.

Android only installs an update signed with the same key as before. Set `MISTLEFOE_KEYSTORE` and
`MISTLEFOE_KEYSTORE_PASSWORD` to use yours (alias `mistlefoe`), or in CI the secrets `ANDROID_KEYSTORE_BASE64`
and `ANDROID_KEYSTORE_PASSWORD`. Otherwise a debug key is used.

A debug build can play on a server on your computer:

```sh
cd client/android && ./gradlew installDebug
adb shell am start -n game.mistlefoe/.MainActivity -e server ws://10.0.2.2:4000/ws  # from the emulator
```

### Releases

CI builds every target, then starts each app on a clean machine and checks that it connects to its server.
To release, change `VERSION`, commit, and push a matching tag:

```sh
git tag v0.2.0 && git push origin v0.2.0
```

## How to play

```mermaid
flowchart LR
    A([Lobby]) --> B([Countdown<br>8 s]) --> C([Hide<br>28 s]) --> D([Hunt<br>3 min]) --> E([Results<br>12 s]) --> A
```

- 🙈 **Hiders** turn into props and survive the hunt. Caught hiders join the seekers.
- ❄️ **Seekers** throw snowballs. Every miss costs warmth, and a cold seeker has to stop and thaw.

| Key | Action |
| --- | --- |
| <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd>, <kbd>Space</kbd> | Walk, hop |
| <kbd>Q</kbd> / <kbd>E</kbd> | Turn the camera |
| <kbd>F</kbd> or click | Become the prop (hider) |
| Wheel or <kbd>R</kbd>, <kbd>Shift</kbd> | Rotate the disguise, drop it |
| Hold click | Throw snowballs (seeker) |
| <kbd>1</kbd> <kbd>2</kbd> <kbd>3</kbd> | Tools |
| <kbd>T</kbd> | Taunts |
| <kbd>Enter</kbd>, <kbd>Tab</kbd>, <kbd>Esc</kbd> | Chat, player list, menu |

On a phone or tablet:

| Touch | Action |
| --- | --- |
| Drag on the left | Walk |
| **Hide**, or tap a prop in reach | Become the prop (hider) |
| Tap or hold anywhere | Throw snowballs there (seeker) |
| Buttons | Hop, turn the camera, tools, taunts, menu |

The Android app also takes a controller, as soon as one is connected. The buttons are shown on the screen,
and touching it switches back.

| Controller | Action |
| --- | --- |
| Left stick, <kbd>A</kbd> | Walk, hop |
| <kbd>LB</kbd> / <kbd>RB</kbd> | Turn the camera |
| <kbd>X</kbd>, <kbd>B</kbd>, D-pad down | Become the prop, turn back, rotate the disguise (hider) |
| Right stick, <kbd>RT</kbd> | Aim, throw snowballs (seeker) |
| D-pad left, up, right | Tools |
| <kbd>Y</kbd>, <kbd>View</kbd>, <kbd>Menu</kbd> | Taunts, player list, menu |

On an iPhone, **Add to Home Screen** plays it full screen. In a browser on Android
there is a switch in Settings.

## Under the hood

```mermaid
flowchart LR
    subgraph Client["C++ client · bgfx + EnTT"]
        W[Web<br>WebGL2]
        M[macOS<br>Metal]
        D[Windows<br>Direct3D 11]
        L[Linux<br>OpenGL ES 3]
        A[Android<br>OpenGL ES 3]
    end
    S["Elixir server<br>one process per room"]
    J[("shared/*.json<br>rules and map")]
    Client <-- WebSocket --> S
    J -. compiled into .-> Client
    J -. compiled into .-> S
```

The server decides everything except a player's own walking, which it checks against a speed limit and
the walls. Seekers are not sent hider positions while hiders are hiding.

| Path | What's there |
| --- | --- |
| `shared/game.json` | Props, taunts, upgrades, prices and timings |
| `shared/village.json` | The map, written by `scripts/gen_village.py` |
| `client/src/gfx` | Renderer, and the code that models every prop and building |
| `client/src/game` | Game state, scene and screens; `touch.cpp` has the touch controls and menus |
| `client/src/platform` | The only platform-specific code |
| `client/android` | The Android project and its Java half |
| `client/shaders` | `fs_pixel.sc` holds the port of `RenderPixelatedPass` |
| `server/lib/mistlefoe/room.ex` | Rooms and the rules |

After changing anything in `shared/`, rebuild the client and restart the server.

## Tests

```sh
(cd server && mix test)
cmake -S . -B build/native -G Ninja -DMF_BUILD_TESTS=ON && cmake --build build/native && build/native/mistlefoe_tests
```
