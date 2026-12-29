# Notes for AI agents working on this project

## What this is

RocketLeagueRGB is an OpenRGB plugin (C++17, Qt 6) that turns Rocket League
match events (from the game's official local Stats API) into effects on RGB
devices. Linux and Windows: developed on Fedora with KDE Wayland, Rocket
League through Steam/Proton; OpenRGB 1.1 (plugin API 5; release 0.2.0 was the
last for OpenRGB 1.0rc2). Windows builds (`.github/workflows/windows.yml`) use
MSVC 2022 and Qt 6.8.3, like OpenRGB 1.1's own Windows build. A version tag
(`v0.3.0`, matching `project(VERSION)` in CMakeLists.txt) makes the GitHub
release with both files (`.github/workflows/release.yml`). It draws on
several devices at once (e.g. a keyboard and a game controller's light bar): `App` keeps one engine and
player per device in use. Tested devices and their quirks: `docs/devices/`.

There used to be a Python version (0.1.0). It is no longer part of this
repository and is not to be kept in step.

## Layout and build

- `src/core` has no OpenRGB code and is tested on its own; `src/plugin` is the
  OpenRGB side. Build and test: see `README.md`. Run `ctest` (with
  `QT_QPA_PLATFORM=offscreen`) before committing; the `plugin` test needs
  `OPENRGB_DIR`.
- Build against the OpenRGB source of the version that runs (OpenRGB 1.1:
  commit 8e16de2, fetched by `scripts/get-openrgb.sh`); the interfaces must
  match.

## OpenRGB rules

- The `openrgb` program exports no symbols. Use only the virtual functions of
  `OpenRGBPluginAPIInterface` and `RGBControllerInterface`, never OpenRGB's
  other functions or `mode`/`zone` constructors. `nm -DC --undefined-only` on
  the `.so` must show no OpenRGB names. Don't use `SetDeviceDescriptionJSON`:
  it returns a new object the interface can't delete.
- OpenRGB 1.1 reads the plugin's Qt metadata (`RocketLeagueRGB.json`, made
  from `src/plugin/RocketLeagueRGB.json.in`) before loading it, and skips a
  plugin without `OpenRGBPluginAPIVersion` and `Id` ("does not have a MetaData
  field" in OpenRGB's log).
- OpenRGB calls `Unload()` when its window closes and on suspend, then unloads
  the library and later makes a new plugin object. Delete the widget in
  `Unload()`; keep the tray menu (OpenRGB still reads it) but disconnect it.
- `ResourceManagerUpdated` etc. come from other threads.
  `DEVICE_LIST_UPDATED` comes before controllers are deleted (rescan, unplug):
  drop pointers that are gone right there, under the lock.
- Don't take a device before device detection has finished
  (`GetDetectionPercent() < 100`). Finding a device can reset another (some
  devices are listed twice, in 1.1 too), so everything is sent again on
  detection end.
- OpenRGB's device thread clears its UpdateMode/UpdateLEDs request flags
  after sending, so a request made while it sends is lost (effects off and on
  quickly left the profile's mode on). In API 5 plugins can't set
  `CONTROLLER_FLAG_RESET_BEFORE_UPDATE` (fields are protected), so after a
  mode change the plugin sends the mode (and per-LED colours) once more about
  500 ms later (`OpenRGBDevice::settle`).
- Some devices miss the mode sent when they are taken over (the keyboard did,
  after a profile's hardware mode had been on for minutes): the first picture
  goes once more after 1 s.
- OpenRGB doesn't read a device's mode from the hardware. Without a loaded
  profile, its `active_mode` is a guess: always send the mode when taking over.
  To give the device back, the plugin reads the device's part of an OpenRGB
  profile from `<config>/profiles/*.json` and applies it through the
  interface, matching devices like OpenRGB's ProfileManager does
  (`LoadProfile` in the API would load every device). OpenRGB's start profile
  is in `GetSettings("ProfileManager")["open_profile"]`.
- OpenRGB keeps colours as 0x00BBGGRR. Its `ToRGBColor` macro doesn't bracket
  its arguments; convert by hand.
- OpenRGB's Windows build ships no Qt Network (`windeployqt --no-network`):
  a plugin linking it doesn't load ("not compatible" in the plugin list). The
  core and plugin use only Qt Core, Gui and Widgets; `TcpSocket` talks to the
  game on the system's sockets. Only tests may use Qt Network.
- moc can't read some raw string literals (`R"(...)"`): it then writes an empty
  `.moc` file and linking fails with "undefined vtable". Use plain strings in
  files with `Q_OBJECT`.
- Logs: `qInfo` lines starting with `[RocketLeagueRGB]` go to OpenRGB's log
  (`~/.config/OpenRGB/logs`) through `LogEntry`, and to journald when
  OpenRGB isn't started from a terminal.
- `tests/plugin_host.cpp` loads the plugin with a fake API and fake devices
  built on OpenRGB's `RGBController.cpp` (with small LogManager and
  StringUtils stand-ins). Fakes must call `Shutdown()` in their destructor.

## Conventions

- `Engine` stays free of I/O. Every effect gets a test, and is checked against
  `tests/data/bot_match.jsonl` where the recording has the event.
- Keep device writes low: only changed pictures, rate limit. Whether colour
  changes wear a device's memory is unknown.
- Nothing runs while the game is closed except the Stats API reconnect timer.
- Never add real player names, platform IDs or recordings to the repository.
  Recordings contain them; anonymise first.
- User-facing text: plain language, short sentences.
- Main files (README, roadmap, changelog, contributing) name no specific
  device and say "device" where a statement isn't keyboard-only. Device
  models, quirks, test status and device-specific open work go in
  `docs/devices/` (one page per device, listed in its README).

## Facts that took effort to find

- The game sends `GoalScored` again during goal replays and highlights; events
  between `GoalReplayStart` and `GoalReplayEnd`, and after `MatchEnded`, are
  ignored.
- Values that are zero or false are left out of `UpdateState` (e.g. `Boost`).
- Goals and stat events carry only names, no IDs: the engine learns the user's
  name from `UpdateState` by their ID.
- `UpdateState`'s `Game.Target` (Name, Shortcut, TeamNum, no ID) is the player
  the camera follows: the user in their own match, others in replays and
  after the match. With no player chosen, the app takes it, matched by
  Shortcut.
- One crossbar hit can send up to seven `CrossbarHit` messages; only those with
  `ImpactForce` >= 300 count (adjustable under Advanced).
- Countdown to kickoff is exactly 4 seconds (`CountdownBegin` to `RoundStarted`).
- Device-specific facts (protocols, LED tables, driver bugs) are in
  `docs/devices/`.
