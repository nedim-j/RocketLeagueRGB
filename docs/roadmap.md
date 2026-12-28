# Roadmap

Plans, roughly in order. Ideas and help are welcome: please open an issue.

## Now: 0.x, Linux, one keyboard

- [x] Match events as effects, through the official Stats API
- [x] CHERRY MX BOARD 3.0S FL RGB with confirmed USB writes
- [ ] Packages: AUR, Fedora COPR
- [ ] Find out whether colour changes wear the keyboard's memory

## Next: any keyboard OpenRGB supports

[OpenRGB](https://openrgb.org) controls thousands of RGB devices on Linux,
Windows and macOS.

- [ ] Draw effects through the OpenRGB SDK for any keyboard, matching keys by
      their LED names ("Key: F1") instead of fixed positions
- [ ] Keep the direct driver for keyboards where OpenRGB has problems
- [ ] Report the two Cherry bugs found here to OpenRGB, with fixes:
      the keyboard listed twice
      ([#6017](https://gitlab.com/CalcProgrammer1/OpenRGB/-/issues/6017)) and
      replies not being matched to packets

## Goal: everything inside OpenRGB, as a plugin

OpenRGB plugins are libraries (`.so` on Linux, `.dll` on Windows) that get their
own tab in the OpenRGB window and can add entries to its tray menu. OpenRGB
installs and removes them under Settings → Plugins. The plugin has to be written
in C++ with Qt, against OpenRGB's plugin API (version 4 in OpenRGB 1.0).

Planned layout of the "Rocket League" tab:

| Part | Does |
|---|---|
| On/off switch | Starts and stops the effects; also in the tray menu |
| Status | Game connected? Which player are you? Keyboard found? |
| Setup button | Switches the game's Stats API on, with a backup of its file |
| "Which player am I?" | Picks you from the players of the current match |
| Effects list | On/off, colour picker and "Preview" button for every effect |
| Undo button | Restores the game's file and resets all settings, ready to set up again |

What OpenRGB already provides:

- **Start at system start:** OpenRGB's "Start at Login" and "Start Minimized"
  settings, plus a plugin setting for whether the effects start switched on.
- **Uninstall:** Settings → Plugins → "Remove Plugin", after the undo button.
- **Keyboard access:** OpenRGB's own drivers and udev rules, so no separate
  service and no extra udev rule.

Steps:

- [ ] Build environment: OpenRGB's plugin headers, Qt, CMake; an empty plugin
      that shows a tab in OpenRGB 1.0
- [ ] Port the effect engine (`effects.py`) and the player to C++; turn the
      Python tests and `tests/data/bot_match.jsonl` into C++ tests
- [ ] Stats API client in C++ (Qt WebSockets)
- [ ] The tab: on/off, status, setup, player selection, effects list
- [ ] Fix the Cherry bugs in OpenRGB itself, so the plugin can use OpenRGB's
      driver: replies matched to packets, and the keyboard listed twice
      ([#6017](https://gitlab.com/CalcProgrammer1/OpenRGB/-/issues/6017))
- [ ] Any keyboard: keys found by their LED names ("Key: F1")
- [ ] Release builds for Linux; later Windows (same code)

The Python version stays until the plugin can do everything it does.

## Ideas

- Special goal effects: hat trick, long goal, backwards goal
- Epic saves stronger than normal saves
- Supersonic glow
- Effects for spectating and replays
