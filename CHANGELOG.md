# Changelog

All notable changes are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.1.0] - 2026-12-28

### Added

- Effects for goals, crossbar and post hits (with a green variant for goals off
  the bar), saves, assists, demolitions, kickoff countdown, overtime, the last
  10 seconds, and win or loss.
- Team colour as the base lighting, boost bar on F1 to F12, live score on the
  number row and numpad.
- Direct, confirmed USB writes for the CHERRY MX BOARD 3.0S FL RGB. Your normal
  lighting is read from OpenRGB and put back after each match.
- `setup` command: creates the settings file, switches the game's Stats API on
  (Steam and Proton) and checks keyboard access.
- `--dry-run`, `--record` and `--replay` for trying effects without the game.
- systemd user service and udev rule.

[Unreleased]: https://github.com/nedim-j/RocketLeagueRGB/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/nedim-j/RocketLeagueRGB/releases/tag/v0.1.0
