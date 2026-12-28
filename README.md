# RocketLeagueRGB

[![Tests](https://github.com/nedim-j/RocketLeagueRGB/actions/workflows/ci.yml/badge.svg)](https://github.com/nedim-j/RocketLeagueRGB/actions/workflows/ci.yml)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
![Platform: Linux](https://img.shields.io/badge/platform-Linux-informational)

Your keyboard reacts to Rocket League: goals, saves, demolitions, crossbar hits,
kickoff countdown, boost and the live score.

- **Works with Easy Anti-Cheat.** It only reads Rocket League's official
  [Stats API](https://www.rocketleague.com/en/developer/stats-api). It changes
  nothing in the game, so no BakkesMod and no mods.
- **Made for Linux.** It works with Rocket League running through Proton.
- **Your lighting stays yours.** After a match, your normal lighting comes back.

<!-- A short GIF or video of the keyboard in a match goes here. -->

## Effects

| In the game | On the keyboard |
|---|---|
| During a match | Your team's colour |
| Kickoff countdown | Four white flashes, then green at "GO" |
| You score | White flashes over your team colour |
| Someone else scores | The scoring team's colour, flashing |
| Ball hits the crossbar or a post | Red flash, then a red wave from where it hit, three times |
| Your team scores off the bar | The waves continue in green |
| You save or assist | Two short flashes |
| Demolition | Flashes in the colour of whoever was demolished. If it's you: dark until you respawn |
| Boost | F1 to F12 as a bar |
| Score | Blue's goals on the number row, orange's on the numpad |
| Overtime | Pink flashes |
| Last 10 seconds | One pulse per second, red for the last three |
| Win or loss | Green flashes, or dark red |

Every colour and effect can be changed or switched off.

## Supported hardware

| Keyboard | Status |
|---|---|
| CHERRY MX BOARD 3.0S FL RGB (`046a:0079`) | Tested |
| Other keyboards | Planned, through [OpenRGB](https://openrgb.org); see the [roadmap](docs/roadmap.md) |

If you'd like your keyboard supported, please
[open an issue](https://github.com/nedim-j/RocketLeagueRGB/issues/new/choose).

## Requirements

- Linux, Python 3.11 or newer
- Rocket League on Steam (Proton). Other launchers work if you point `setup` to
  the game's settings file.
- Recommended: [OpenRGB](https://openrgb.org) running as a server. RocketLeagueRGB
  asks it for your normal lighting so it can put it back. Without it, the
  keyboard turns white after a match (configurable).

## Installation

```sh
pipx install git+https://github.com/nedim-j/RocketLeagueRGB
```

Allow your user to control the keyboard. This isn't needed if OpenRGB's udev
rules are installed, for example from Fedora's `openrgb-udev-rules` package:

```sh
sudo cp packaging/udev/70-rocketleague-rgb.rules /etc/udev/rules.d/
sudo udevadm control --reload && sudo udevadm trigger
```

## Setup

Close Rocket League, then run:

```sh
rocketleague-rgb setup
```

This creates your settings file, switches the game's Stats API on and checks
that the keyboard is reachable. The original game file is kept as
`TAStatsAPI.ini.bak`.

Then start a match with this running:

```sh
rocketleague-rgb
```

The first time, the log lists every player in the match with their ID. Put yours
into `~/.config/rocketleague-rgb/config.toml`:

```toml
[player]
primary_id = "Steam|76561190000000000|0"
```

## Start at login

```sh
mkdir -p ~/.config/systemd/user
cp packaging/systemd/rocketleague-rgb.service ~/.config/systemd/user/
systemctl --user daemon-reload
systemctl --user enable --now rocketleague-rgb
journalctl --user -u rocketleague-rgb -f   # the log
```

## Configuration

`rocketleague-rgb defaults` prints every setting with its default. Put only what
you want to change into `~/.config/rocketleague-rgb/config.toml`, for example:

```toml
[colors]
orange = "FF8800"
crossbar = "FF00FF"

[effects]
boost = false
```

Restart afterwards: `systemctl --user restart rocketleague-rgb`.

## Trying it without the game

```sh
rocketleague-rgb --dry-run --replay tests/data/bot_match.jsonl --speed 4
```

`--dry-run` draws the keyboard in the terminal instead of lighting it.
`--record FILE` saves the game's messages so you can replay them. Recordings
contain player names.

## How it works

Rocket League sends match events to a local WebSocket (`ws://127.0.0.1:49124`).
RocketLeagueRGB turns them into lighting effects and sends those to the keyboard
over USB. Each USB packet is confirmed by the keyboard before the next one goes
out, and only the parts of the picture that changed are sent. Details are in
[docs/cherry-protocol.md](docs/cherry-protocol.md).

## Uninstall

```sh
systemctl --user disable --now rocketleague-rgb
rm ~/.config/systemd/user/rocketleague-rgb.service
pipx uninstall rocketleague-rgb
rm -r ~/.config/rocketleague-rgb
sudo rm -f /etc/udev/rules.d/70-rocketleague-rgb.rules
```

To switch the Stats API off again, close the game and rename
`TAStatsAPI.ini.bak` back to `TAStatsAPI.ini`.

## Contributing

Bug reports, keyboard support and new effects are welcome. See
[CONTRIBUTING.md](CONTRIBUTING.md).

## Made with AI assistance

This project was created with the help of AI coding agents (Claude, by
Anthropic). A human set the goals, made the decisions and tested everything on
real hardware in real matches. The code, tests and documentation were largely
written by the AI and reviewed by the maintainer.

## License and disclaimer

[GPL-3.0-or-later](LICENSE).

This is a fan project. It is not affiliated with or endorsed by Psyonix, Epic
Games or Cherry. Rocket League is a trademark of Psyonix LLC. CHERRY is a
trademark of Cherry Europe GmbH.
