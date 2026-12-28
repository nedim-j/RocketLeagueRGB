# Devices

What the plugin can do depends on the device. This folder has one page per
device that has been tried, with its quirks and the work still open for it.
General plans are in the [roadmap](../roadmap.md).

If your device works, or doesn't, please
[open an issue](https://github.com/nedim-j/RocketLeagueRGB/issues/new/choose).

## Tried so far

| Device | Type | USB ID | Status | Notes |
|---|---|---|---|---|
| CHERRY MX BOARD 3.0S FL RGB | Keyboard | `046a:0079` | Tested in real matches, OpenRGB 1.0rc2 | [notes](cherry-mx-board-3.0s.md) |

## What a device needs

The plugin draws through OpenRGB. A device works if OpenRGB can set its
lights one by one (a "Direct" or per-LED mode).

Right now the plugin draws on one device at a time, and is made for
keyboards. Drawing on several devices at once, such as a keyboard and a
controller's light bar, is planned (see the [roadmap](../roadmap.md)).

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
