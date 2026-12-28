# Changelog

All notable changes are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

## [Unreleased]

RocketLeagueRGB is now an OpenRGB plugin. The Python version (0.1.0) is no
longer part of this project.

### Added

- OpenRGB plugin (C++ and Qt): a "Rocket League" tab with a large on/off
  button (also in the tray menu), and the tabs Effects, Setup and Options.
- Set up, choosing yourself from the players of the current match, and Undo,
  all in the tab.
- Every effect with an on/off switch, colour pickers and a preview. A picture
  of the device shows the match or the preview live.
- Works with any device OpenRGB can set light by light; made for keyboards so
  far. On keyboards, the boost bar can move to another row.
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

[Unreleased]: https://github.com/nedim-j/RocketLeagueRGB/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/nedim-j/RocketLeagueRGB/releases/tag/v0.1.0
