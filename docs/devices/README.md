# Devices

What the plugin can do depends on the device. This folder has one page per
device that has been tried, with its quirks and the work still open for it.
General plans are in the [roadmap](../roadmap.md).

If your device works, or doesn't, please
[open an issue](https://github.com/nedim-j/RocketLeagueRGB/issues/new/choose).

## Tried so far

| Device | Type | USB ID | Status | Notes |
|---|---|---|---|---|
| CHERRY MX BOARD 3.0S FL RGB | Keyboard | `046a:0079` | Tested in real matches, OpenRGB 1.0rc2 and 1.1, Linux and Windows | [notes](cherry-mx-board-3.0s.md) |
| Sony DualShock 4 | Game controller | `054c:09cc` | Works in real matches, OpenRGB 1.0rc2 and 1.1, Linux and Windows | [notes](sony-dualshock-4.md) |

## What a device needs

The plugin draws through OpenRGB. A device works if OpenRGB can set its
lights one by one (a "Direct" or per-LED mode).

It draws on several devices at once. Keyboards and game controllers are used
by default, each model once (OpenRGB lists some twice). Other devices, such
as a mainboard or a mouse, are used once ticked under Setup → Devices.

| Device has | Team colour and flashes | Boost | Score |
|---|---|---|---|
| Keys with names, or a key table | Yes | A bar on a row of keys | On the number keys |
| Rows of lights | Yes | A bar on a row | No |
| A few lights | Yes | The whole device fades to the boost colour | No |

## After a match

Each device gets its own lighting back:

1. from an OpenRGB profile that has the device (see the README);
2. otherwise, for devices with only a per-LED mode, from the colour Linux
   gave them, if Linux shows it (e.g. a game controller's light bar);
3. otherwise, the mode and colours OpenRGB had before the match.

## Keyboards: how keys are found

- Most OpenRGB drivers name their keys ("Key: F1"). The plugin uses those names
  for the boost bar and the score.
- Some drivers only number their lights. For known keyboards, the plugin has a
  built-in table of which light is which key.
- Other keyboards without key names still get every effect. The boost bar can
  use a whole row, and the score is left out.
- Keyboards without a number pad show orange's score on the row below the
  number row.

## Adding a device page

Name the file after the model, e.g. `vendor-model.md`. Write down:

- the USB ID and the OpenRGB version you tried;
- how OpenRGB lists it (name, modes, zones, LED names);
- anything the plugin has to do differently for it;
- open work, with links to OpenRGB issues.
