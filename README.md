# RocketLeagueRGB

[![Tests](https://github.com/nedim-j/RocketLeagueRGB/actions/workflows/ci.yml/badge.svg)](https://github.com/nedim-j/RocketLeagueRGB/actions/workflows/ci.yml)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
![Platform: Linux | Windows](https://img.shields.io/badge/platform-Linux%20%7C%20Windows-informational)

An [OpenRGB](https://openrgb.org) plugin: your RGB devices react to your Rocket League
match. Goals, saves, demolitions, crossbar hits, the kickoff countdown, your boost and
the live score.

- **Works with Easy Anti-Cheat.** It only reads Rocket League's official
  [Stats API](https://www.rocketleague.com/en/developer/stats-api). It changes
  nothing in the game, so no BakkesMod and no mods.
- **Everything inside OpenRGB.** A "Rocket League" tab with setup, colours,
  previews and a live picture of your device. No extra service.
- **Any device OpenRGB can set light by light.** Effects adapt to the device's
  layout.
- **Your lighting stays yours.** After a match, your devices get their own
  lighting back, without you doing anything.
- **Linux and Windows.** On Linux it works with Rocket League running
  through Proton.

<!-- A short GIF or video of the effects in a match goes here. -->

## Default Effects

| In the game | On your device |
|---|---|
| During a match | Your team's colour |
| Kickoff countdown | Four white flashes, then green at "GO" |
| You score | White flashes over your team colour |
| Someone else scores | The scoring team's colour, flashing |
| Ball hits the crossbar or a post | Red flash, then a red wave from where it hit, three times |
| Your team scores off the bar | The waves continue in green |
| You save or assist | Two short flashes |
| Demolition | Flashes in the colour of whoever was demolished, or a colour you choose. If it's you: dark until you respawn |
| Boost | On keyboards, a bar on F1 to F12 or another row. On other devices, the whole device fades to the boost colour |
| Score | On keyboards: blue's goals on the number row, orange's on the number pad. Or both on one row: a shared key shows a mix of both colours |
| Overtime | Pink flashes |
| Last 10 seconds | One pulse per second, red for the last three |
| Win or loss | Green flashes, or dark red |

Every effect has an on/off switch, colour pickers and a Preview button. Under
"Advanced" you can change how often and how long each one flashes.

## Requirements

- Linux or Windows
- OpenRGB 1.1 (plugin API 5), with a device it can set light by light. For
  OpenRGB 1.0rc2 (plugin API 4, such as Fedora's `openrgb-1.0~rc2` package),
  use release 0.2.0.
- Keep OpenRGB up to date. The plugin is made for the newest OpenRGB release.
  Distribution repositories, Fedora's for example, often still have an older
  version. Take OpenRGB from [openrgb.org](https://openrgb.org/releases.html)
  (the project's own packages and AppImage), or build it from its source (see
  [Build OpenRGB yourself](#build-openrgb-yourself)).
- Rocket League on Steam (on Linux through Proton), or from Epic Games on
  Windows. Other launchers work, but you switch the
  Stats API on yourself (see [Known limits](#known-limits)).

## Devices

The plugin draws through OpenRGB, on any device OpenRGB can set light by light,
and on several at once: a keyboard and a game controller's light bar, for
example. Keyboards and game controllers are used by default; other devices
once you tick them under Setup → Devices.

If a device you plug in later (a game controller, for example) doesn't show
up in OpenRGB or in the plugin, press "Rescan Devices" in OpenRGB. The plugin
picks it up as soon as the rescan is done.

Effects adapt to each device. On keyboards, the boost bar and the score use
keys, found by their names in OpenRGB. On devices without keys, the boost
fades the whole device from your team colour to the boost colour.

With more than one device, the Effects tab shows them side by side. Choose
one above its picture, and the settings below are for that device alone:
its effects, colours and flash lengths. Show flashes only on the keyboard,
for example, and only the team colour on the controller. Settings that need
keys, like the score, are hidden for devices without them.

Which devices have been tried, and what's known about each:
[docs/devices](docs/devices/README.md). If your device doesn't work, please
[open an issue](https://github.com/nedim-j/RocketLeagueRGB/issues/new/choose).

## Install

1. Download the plugin file for your system from the
   [latest release](https://github.com/nedim-j/RocketLeagueRGB/releases/latest):
   `libRocketLeagueRGB.so` for Linux, `libRocketLeagueRGB.dll` for Windows.
2. In OpenRGB: Settings → Plugins → "Install Plugin", and choose the file.
3. Restart OpenRGB. The "Rocket League" tab appears.

To update, install the new file the same way: it replaces the old one, and
your settings stay.

Built it yourself (see [Build](#build))? Install it with
`cmake --install build --prefix ~/.config/OpenRGB/plugins`, or choose
`build/libRocketLeagueRGB.so` under "Install Plugin".

Run only one OpenRGB: the window. If you also run `openrgb --server`, stop it.

## Build

You need CMake, a C++17 compiler, Qt 6 (the same as your OpenRGB) and OpenRGB's
source code at the version you run. On Fedora:

```sh
sudo dnf install cmake gcc-c++ qt6-qtbase-devel
```

On Debian or Ubuntu: `sudo apt install cmake g++ qt6-base-dev libgl-dev`.

Get OpenRGB's source and build. The default is the OpenRGB 1.1 release; pass
another commit if your OpenRGB is a different build:

```sh
scripts/get-openrgb.sh
cmake -B build -DOPENRGB_DIR="$PWD/third_party/OpenRGB" -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

On Windows, the steps are in `.github/workflows/windows.yml` (MSVC 2022 and
Qt 6.8.3, like OpenRGB 1.1's own Windows build).

The plugin is tied to OpenRGB's plugin interface. Built against another
OpenRGB version, it may not load, or it can crash OpenRGB. When you update
OpenRGB, update the plugin too.

### Build OpenRGB yourself

If your distribution's OpenRGB is too old, build the release from OpenRGB's
own repository. On Fedora, first remove the old package
(`sudo dnf remove openrgb openrgb-udev-rules`), then:

```sh
sudo dnf install gcc-c++ make qt6-qtbase-devel qt6-linguist hidapi-devel libusb1-devel mbedtls-devel
git clone --depth 1 --branch release_1.1 https://codeberg.org/OpenRGB/OpenRGB.git
cd OpenRGB && mkdir build && cd build
qmake6 ../OpenRGB.pro PREFIX=/usr/local
make -j"$(nproc)"
sudo make install
sudo /usr/local/bin/openrgb --generate-udev-rules /etc/udev/rules.d/60-openrgb.rules
sudo udevadm control --reload-rules && sudo udevadm trigger
```

To remove it again, run `sudo make uninstall` in the same folder.
Your OpenRGB settings and profiles stay; OpenRGB 1.1 converts old profiles
the first time it starts.

## If something doesn't work

- **No "Rocket League" tab:** your OpenRGB is probably older or newer than the
  plugin. Check its version with `openrgb --version` (or "About OpenRGB"),
  update OpenRGB (see [Requirements](#requirements)), and use the plugin built
  for that version.
- **A device is missing:** press "Rescan Devices" in OpenRGB. If it still
  doesn't show up in OpenRGB itself, update OpenRGB: newer releases support
  more devices.
- **A device acts strangely:** update OpenRGB first, then see
  [docs/devices](docs/devices/README.md).
- **Logs:** OpenRGB's log files are in `~/.config/OpenRGB/logs` on Linux and
  in `%APPDATA%\OpenRGB\logs` on Windows. The plugin's
  lines start with `[RocketLeagueRGB]`. Please add them when you
  [open an issue](https://github.com/nedim-j/RocketLeagueRGB/issues/new/choose).

## Setup

In OpenRGB's "Rocket League" tab, under **Setup**:

1. Close Rocket League and press **Set up**. It switches the game's Stats API
   on. The game's file is backed up first, with `.bak` added to its name.
2. Start a match. The plugin finds you by itself: it takes the player the
   game's camera follows. If that's ever the wrong player, choose yourself
   under "Which player are you?" and press **This is me**.

That's all. From now on, the effects start with every match.

A game update or a fresh install can switch the Stats API off again. The tab
then says so: close Rocket League and press **Set up** again.

To start with your computer, switch on "Start at Login" (and "Start Minimized")
in OpenRGB's settings.

## Using it

At the top of the tab is a large **Effects ON / OFF** button. It's also in
OpenRGB's tray menu, and it's kept across restarts.

The tab has three parts:

- **Effects:** a picture of a device, showing your match, a preview or your
  own lighting. With several devices, choose which one above the picture. Below it, every effect with its switch, colours and Preview
  button. The picture stays in view while the list scrolls. To move the boost
  bar, choose a row next to "Boost bar", or press "Pick a row…" and click a key
  in the picture.
- **Setup:** the status (game, player), the devices to use, Set up, choosing
  yourself, and Undo.
- **Options:** previews on the device, the device update limit, and the
  lighting after a match.

### Your lighting after a match

When you leave a match or close the game, each device gets its own lighting
back. You don't have to do anything.

If you close the game during a match (Alt+F4, for example), the match
lighting can stay for a few seconds. This is normal: the game keeps its
connection open until it has fully shut down, and the plugin gives the
lighting back the moment that connection closes.

The plugin uses an OpenRGB profile for this, if you have one with your
device. "Automatic" means:

1. the profile OpenRGB loads when it starts, if that profile has your
   device;
2. otherwise your first profile with your device;
3. otherwise, for a device with only a per-LED mode (like a game
   controller's light bar), the colour Linux gave it;
4. otherwise the mode and colours OpenRGB had before the match.

To change the lighting after a match, set up your device in OpenRGB's
Devices tab and save it as a profile. You can also pick a profile under
Options → "After a match". Only the devices the plugin used are changed.

A separate "Rocket League" profile isn't needed. OpenRGB profiles are fixed
lighting; the plugin takes over the device by itself during a match.

### What runs in the background

Nothing outside OpenRGB. Inside OpenRGB, while the game is closed, the plugin
only tries every 3 seconds to connect to the game's Stats API on your own
computer (`127.0.0.1`). It doesn't touch any device until you are in a
match.

## Uninstall

1. Press **Undo** under Setup. It puts the game's file back and resets the
   plugin's settings.
2. OpenRGB: Settings → Plugins → "Remove Plugin".

## Tests

```sh
cmake -B build -DOPENRGB_DIR="$PWD/third_party/OpenRGB"
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

Without `OPENRGB_DIR`, only the parts that don't need OpenRGB are built and
tested. The tests need no device and no game: `tests/data/bot_match.jsonl`
is a real, anonymised match.

| Test | Covers |
|---|---|
| `engine` | Every effect, device layouts, previews, the recorded match |
| `player` | Timing, priorities, the write limit, outages |
| `stats` | The Stats API client: WebSocket, TCP fallback, reconnects |
| `setup` | Finding the game's file, switching the API on, Undo, settings |
| `app` | On/off, previews, choosing a player, Set up and Undo together |
| `plugin` | The built plugin, loaded like OpenRGB loads it, with a fake device and the recorded match. Saves pictures of the tab to `build/pictures`. |

## How it's built

| Folder | Contents |
|---|---|
| `src/core` | Everything without OpenRGB: effect engine, player, Stats API client, game setup, settings, device layouts. Qt Core only. |
| `src/plugin` | The OpenRGB side: the plugin, the tab, the device picture, writing to devices |
| `tests` | Qt Test tests, the plugin host, and the recorded match |
| `docs` | Notes on each device, the roadmap |

Rocket League sends match events to a local WebSocket (`ws://127.0.0.1:49124`).
The plugin reads them with a small reader of its own (`StatsClient.cpp`, on the
system's sockets in `TcpSocket.cpp`), so it needs nothing beyond what OpenRGB
ships: Qt Core, Gui and Widgets. The engine turns events into effects;
the player plays them and limits how often the device is written.

OpenRGB's program exports no functions for plugins to link against. So the
plugin only calls virtual functions of OpenRGB's classes and reads their
fields. The `plugin` test checks this: it fails to load if anything else is
used.

## Known limits

- "Set up" finds Steam installs, and on Windows also Epic Games in its
  default folder. For other places, edit the game's `TAStatsAPI.ini` (or
  `DefaultStatsAPI.ini`) yourself: set `PacketSendRate` above 0.
- The plugin files are for 64-bit systems.
- Some devices have their own quirks in OpenRGB; see
  [docs/devices](docs/devices/README.md).

## Contributing

Bug reports, device support and new effects are welcome. See
[CONTRIBUTING.md](CONTRIBUTING.md).

## Made with AI assistance

This project was created with the help of AI coding agents (Claude, by
Anthropic). A human set the goals, made the decisions and tested everything on
real hardware in real matches. The code, tests and documentation were largely
written by the AI and reviewed by the maintainer.

## License and disclaimer

[GPL-3.0-or-later](LICENSE).

This is a fan project. It is not affiliated with or endorsed by Psyonix, Epic
Games, the OpenRGB project or any device maker. Rocket League is a trademark
of Psyonix LLC. Other trademarks belong to their owners.
