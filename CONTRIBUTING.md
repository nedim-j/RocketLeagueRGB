# Contributing

Thanks for helping! Bug reports, support for more keyboards and new effects are
all welcome.

## Development setup

```sh
git clone https://github.com/nedim-j/RocketLeagueRGB
cd RocketLeagueRGB
python3 -m venv .venv
.venv/bin/pip install -e '.[dev]'
.venv/bin/pytest
.venv/bin/ruff check .
```

The tests need no keyboard and no game: the keyboard is simulated, and
`tests/data/bot_match.jsonl` is a real (anonymised) match.

## Where things are

| File | Does |
|---|---|
| `src/rocketleague_rgb/effects.py` | Game events to effects. No I/O, so it's easy to test |
| `src/rocketleague_rgb/player.py` | Plays effects in order and limits how often the keyboard is written |
| `src/rocketleague_rgb/keyboard.py` | Talks to the keyboard (and to OpenRGB, for your normal lighting) |
| `src/rocketleague_rgb/stats_client.py` | Reads the game's Stats API |
| `src/rocketleague_rgb/cli.py` | Command line, `setup` |

## Adding an effect

1. Handle the event in `Engine` in `effects.py`, returning a `Play`.
2. Add its colour and on/off switch to `default_config.toml`.
3. Add a test in `tests/test_core.py`. If you can, also check the effect against a
   recording made with `--record`.
4. Describe it in the README's effects table and in `CHANGELOG.md`.

## Recordings

Recordings made with `--record` contain player names and platform IDs. Before
sharing one in an issue or adding it to the tests, replace them, and remove
`Loadout` entries.

## Pull requests

- One change per pull request, with tests.
- `pytest` and `ruff check .` must pass. GitHub runs both automatically.
- By contributing, you agree that your work is licensed under GPL-3.0-or-later.

Please follow the [Code of Conduct](CODE_OF_CONDUCT.md).
