# RocketLeagueRGB

[![Tests](https://github.com/nedim-j/RocketLeagueRGB/actions/workflows/ci.yml/badge.svg)](https://github.com/nedim-j/RocketLeagueRGB/actions/workflows/ci.yml)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
![Platform: Linux](https://img.shields.io/badge/platform-Linux-informational)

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
- **Made for Linux.** It works with Rocket League running through Proton.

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
| Boost | A bar; on keyboards F1 to F12, or another row |
| Score | On keyboards: blue's goals on the number row, orange's on the number pad. Or both on one row: a shared key shows a mix of both colours |
| Overtime | Pink flashes |
| Last 10 seconds | One pulse per second, red for the last three |
| Win or loss | Green flashes, or dark red |

Every effect has an on/off switch, colour pickers and a Preview button. Under
"Advanced" you can change how often and how long each one flashes.

## Requirements

- Linux
- OpenRGB 1.0 (plugin API 4), with a device it can set light by light
- Rocket League on Steam (Proton). Other launchers work, but you switch the
  Stats API on yourself (see [Known limits](#known-limits)).

## Devices

The plugin draws through OpenRGB, on any device OpenRGB can set light by light.
It finds the keys for the boost bar and the score by their names in OpenRGB,
and adapts the picture in the tab to your device's layout.

Right now it draws on one device at a time and is made for keyboards. Several
devices at once, such as a keyboard and a controller's light bar, are planned
(see the [roadmap](docs/roadmap.md)).

Which devices have been tried, and what's known about each:
[docs/devices](docs/devices/README.md). If your device doesn't work, please
[open an issue](https://github.com/nedim-j/RocketLeagueRGB/issues/new/choose).

## Build

You need CMake, a C++17 compiler, Qt 5 (the same as your OpenRGB) and OpenRGB's
source code at the version you run. On Fedora:

```sh
sudo dnf install cmake gcc-c++ qt5-qtbase-devel
```

On Debian or Ubuntu: `sudo apt install cmake g++ qtbase5-dev`.

Get OpenRGB's source and build. The default matches Fedora's `openrgb-1.0~rc2`
package; pass another commit if your OpenRGB is a different build:

```sh
scripts/get-openrgb.sh
cmake -B build -DOPENRGB_DIR="$PWD/third_party/OpenRGB" -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The plugin uses OpenRGB's classes directly. Built against another OpenRGB
version, it can crash OpenRGB.

## Install

```sh
cmake --install build --prefix ~/.config/OpenRGB/plugins
```

Or use OpenRGB's Settings → Plugins → "Install Plugin" with
`build/libRocketLeagueRGB.so`. Then restart OpenRGB.

Run only one OpenRGB: the window. If you also run `openrgb --server`, stop it.

## Setup

In OpenRGB's "Rocket League" tab, under **Setup**:

1. Close Rocket League and press **Set up**. It switches the game's Stats API
   on. The game's file is backed up first, as `TAStatsAPI.ini.bak`.
2. Start a match and choose yourself under "Which player are you?".

That's all. From now on, the effects start with every match.

To start with your computer, switch on "Start at Login" (and "Start Minimized")
in OpenRGB's settings.

## Using it

At the top of the tab is a large **Effects ON / OFF** button. It's also in
OpenRGB's tray menu, and it's kept across restarts.

The tab has three parts:

- **Effects:** a picture of the device, showing your match, a preview or your
  own lighting. Below it, every effect with its switch, colours and Preview
  button. The picture stays in view while the list scrolls. To move the boost
  bar, choose a row next to "Boost bar", or press "Pick a row…" and click a key
  in the picture.
- **Setup:** the status (game, player, device), Set up, choosing yourself,
  and Undo.
- **Options:** previews on the device, the device update limit, and the
  lighting after a match.

### Your lighting after a match

When you leave a match or close the game, the device gets its own lighting
back. You don't have to do anything.

The plugin uses an OpenRGB profile for this, if you have one with your
device. "Automatic" means:

1. the profile OpenRGB loads when it starts, if that profile has your
   device;
2. otherwise your first profile with your device;
3. otherwise the mode and colours OpenRGB had before the match.

To change the lighting after a match, set up your device in OpenRGB's
Devices tab and save it as a profile. You can also pick a profile under
Options → "After a match". Only the device the plugin used is changed, not
your other devices.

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

`app` fails in `setUpAndUndo` while Rocket League is running: Set up refuses to
change the game's file then.

## How it's built

| Folder | Contents |
|---|---|
| `src/core` | Everything without OpenRGB: effect engine, player, Stats API client, game setup, settings, device layouts. Qt Core and Qt Network only. |
| `src/plugin` | The OpenRGB side: the plugin, the tab, the device picture, writing to devices |
| `tests` | Qt Test tests, the plugin host, and the recorded match |
| `docs` | Notes on each device, the roadmap |

Rocket League sends match events to a local WebSocket (`ws://127.0.0.1:49124`).
The plugin reads them with a small reader of its own (`StatsClient.cpp`), so it
needs nothing beyond what OpenRGB ships. The engine turns events into effects;
the player plays them and limits how often the device is written.

OpenRGB's program exports no functions for plugins to link against. So the
plugin only calls virtual functions of OpenRGB's classes and reads their
fields. The `plugin` test checks this: it fails to load if anything else is
used.

## Known limits

- Linux first. The code is plain Qt and should build on Windows, but that's
  untested. On Windows, "Set up" only looks in Documents\My Games.
- "Set up" finds Steam installs. For other launchers, edit `TAStatsAPI.ini`
  yourself: set `PacketSendRate` above 0.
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
