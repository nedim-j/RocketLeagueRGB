# Changelog

All notable changes are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.3.0] - 2026-12-29

For OpenRGB 1.1, on Linux and Windows.

### Added

- Windows: a plugin file for OpenRGB 1.1 on Windows. Set up finds the game in
  Documents, in Steam and in Epic Games' default folder.
- You are found by yourself: the plugin takes the player the game's camera
  follows. "This is me" is only needed if that's the wrong player.
- The tab says when the game's Stats API is off (never set up, or switched
  off by a game update or a fresh install).
- Each release has the plugin files for Linux and Windows.

### Changed

- Needs OpenRGB 1.1 (plugin API 5) and Qt 6. For OpenRGB 1.0rc2, use 0.2.0.
- Log lines go to OpenRGB's own log too.
- Talks to the game on the system's sockets instead of Qt Network, which
  OpenRGB's Windows build doesn't include.
- After a match, the device's part of an OpenRGB profile is read from the
  profile file.
- A changed mode is sent again shortly after, as OpenRGB can drop a request
  made while it is still sending. This replaces OpenRGB's reset flag, which
  plugins can no longer set.

## [0.2.0] - 2026-12-28

RocketLeagueRGB is now an OpenRGB plugin. The Python version (0.1.0) is no
longer part of this project.

### Added

- OpenRGB plugin (C++ and Qt): a "Rocket League" tab with a large on/off
  button (also in the tray menu), and the tabs Effects, Setup and Options.
- Set up, choosing yourself from the players of the current match, and Undo,
  all in the tab.
- Every effect with an on/off switch, colour pickers and a preview. A picture
  of the device shows the match or the preview live.
- Draws on several devices at once: keyboards and game controllers by
  default, other devices once ticked. Works with any device OpenRGB can set
  light by light. On keyboards, the boost bar can move to another row; on
  devices without keys, the boost fades the whole device.
- With several devices, each has its own effect settings: which effects,
  their colours and flash lengths. The Effects tab shows the devices side by
  side; choose one to change its settings. Settings a device can't use (the
  score without keys) are hidden.
- Switching effects off and on quickly could leave a device on its own
  lighting: OpenRGB dropped a request made while it was still sending. Fixed.
- A device is sent its first picture of a match once more a second later, as
  some devices miss it. Game controllers get their picture again every few
  seconds, as other programs can change their light.
- After a match, a device with only a per-LED mode (a game controller's light
  bar) gets back the colour Linux gave it.
- The score can show on one row: a key both teams share shows a mix of the two
  colours.
- Demolitions can have their own colours instead of the team colours.
- Advanced settings: how often and how long effects flash, crossbar waves and
  how hard a hit must be.
- After a match, the device gets its own lighting back from an OpenRGB
  profile, on its own.

### Removed

- The Python program, its systemd service and udev rule. OpenRGB's own drivers
  and "Start at Login" do their work now.

## [0.1.0] - 2026-12-28

### Added

- Effects for goals, crossbar and post hits (with a green variant for goals off
  the bar), saves, assists, demolitions, kickoff countdown, overtime, the last
  10 seconds, and win or loss.
- Team colour as the base lighting, boost bar on F1 to F12, live score on the
  number row and numpad.
- Direct, confirmed USB writes for one keyboard model. Your normal
  lighting is read from OpenRGB and put back after each match.
- `setup` command: creates the settings file, switches the game's Stats API on
  (Steam and Proton) and checks keyboard access.
- `--dry-run`, `--record` and `--replay` for trying effects without the game.
- systemd user service and udev rule.

[Unreleased]: https://github.com/nedim-j/RocketLeagueRGB/compare/v0.3.0...HEAD
[0.3.0]: https://github.com/nedim-j/RocketLeagueRGB/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/nedim-j/RocketLeagueRGB/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/nedim-j/RocketLeagueRGB/releases/tag/v0.1.0
