# Contributing

Thanks for helping! Bug reports, support for more devices and new effects are
all welcome.

## Development setup

You need CMake, a C++17 compiler and Qt 6 (see the README's
[Build](README.md#build) section for packages).

```sh
git clone https://github.com/nedim-j/RocketLeagueRGB
cd RocketLeagueRGB
scripts/get-openrgb.sh
cmake -B build -DOPENRGB_DIR="$PWD/third_party/OpenRGB"
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

The tests need no device and no game: the device is simulated, and
`tests/data/bot_match.jsonl` is a real (anonymised) match.

## Where things are

| File | Does |
|---|---|
| `src/core/Engine.cpp` | Game events to effects. No I/O, so it's easy to test |
| `src/core/Effects.cpp` | The effects as the tab shows them: names, colours, timings, previews |
| `src/core/Player.cpp` | Plays effects in order and limits how often a device is written |
| `src/core/StatsClient.cpp` | Reads the game's Stats API |
| `src/core/App.cpp` | Ties it together: game, effects, previews, setup |
| `src/plugin/OpenRGBDevice.cpp` | Writes to a device through OpenRGB, and gives it back |
| `src/plugin/RocketLeagueTab.cpp` | The tab |

## Adding an effect

1. Handle the event in `Engine` in `src/core/Engine.cpp`, returning a `Play`.
2. Add it to `effectList()` in `src/core/Effects.cpp`, with its colours, its
   timings and a preview.
3. Add a test in `tests/test_engine.cpp`. If the recorded match has the event,
   also check the effect against it.
4. Describe it in the README's effects table and in `CHANGELOG.md`.

## Adding a device

Most devices need no code: if OpenRGB can set their lights one by one, the
plugin can draw on them. If a device needs something special (a key table,
a workaround for its driver), add that, and write a page for it in
`docs/devices/` (see [docs/devices](docs/devices/README.md)).

## Recordings

Recordings of the Stats API contain player names and platform IDs. Before
sharing one in an issue or adding it to the tests, replace them, and remove
`Loadout` entries.

## Pull requests

- One change per pull request, with tests.
- `ctest` must pass. GitHub runs it automatically.
- By contributing, you agree that your work is licensed under GPL-3.0-or-later.

Please follow the [Code of Conduct](CODE_OF_CONDUCT.md).
