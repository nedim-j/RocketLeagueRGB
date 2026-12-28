# Notes for AI agents working on this project

## What this is

RocketLeagueRGB turns Rocket League match events (from the game's official local
Stats API) into RGB keyboard effects. Python 3.11+, Linux first. Version 0.1.0
works and is tested on a CHERRY MX BOARD 3.0S FL RGB (046a:0079), on Fedora with
KDE Wayland and Rocket League through Steam/Proton.

## Where it's heading

The goal is an OpenRGB plugin (C++/Qt) with everything inside OpenRGB: on/off,
setup, undo, effect settings with colour pickers and previews. See
`docs/roadmap.md`, section "Goal". The Python version is the reference: its
engine is I/O-free and tested against a real, anonymised match.

## Conventions

- `effects.py` stays free of I/O. Every effect gets a test, and is checked
  against `tests/data/bot_match.jsonl` where the recording has the event.
- Keep keyboard writes low: confirmed packets, only changed chunks, rate limit.
  Whether colour changes wear the keyboard's memory is unknown.
- Never add real player names, platform IDs or recordings to the repository.
  Recordings made with `--record` contain them; anonymise first.
- Run `.venv/bin/pytest` and `.venv/bin/ruff check .` before committing.
- User-facing text: plain language, short sentences.

## Facts that took effort to find

- The game sends `GoalScored` again during goal replays and highlights; events
  between `GoalReplayStart` and `GoalReplayEnd`, and after `MatchEnded`, are
  ignored.
- Values that are zero or false are left out of `UpdateState` (e.g. `Boost`).
- Goals and stat events carry only names, no IDs: the engine learns the user's
  name from `UpdateState` by their ID.
- One crossbar hit can send up to seven `CrossbarHit` messages; only those with
  `ImpactForce` >= 300 count.
- Countdown to kickoff is exactly 4 seconds (`CountdownBegin` to `RoundStarted`).
- Keyboard protocol and LED positions: `docs/cherry-protocol.md`. OpenRGB 1.0rc2
  lists this keyboard twice and accepts any report as a packet's reply.
