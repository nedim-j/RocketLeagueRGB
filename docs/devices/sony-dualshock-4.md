# Sony DualShock 4

| | |
|---|---|
| Type | Game controller, one light (the light bar) |
| USB ID | `054c:09cc` (second model, CUH-ZCT2) |
| Tried with | OpenRGB 1.0rc2 and 1.1 (Fedora 44), OpenRGB 1.1 (Windows), over USB |
| Status | Works in real matches over USB |

## In OpenRGB

- One light and one mode, "Direct". The controller has no lighting of its own
  that OpenRGB could go back to.
- Linux sets the light bar itself (blue for player 1, and so on), and shows
  that colour in `/sys/class/leds`. The plugin reads it when it takes the
  controller over, and puts it back after the match. If OpenRGB has a profile
  with the controller, that profile wins.

## What the plugin does with it

- Team colour and all flashes, like on a keyboard.
- No keys, so no score. The boost shows as the whole light bar fading from
  the team colour to the boost colour, in ten steps.

## Known problems

- Each colour OpenRGB sends also sets the controller's rumble to zero. A
  flash while the controller rumbles can cut the rumble short. The plugin
  keeps writes few: only changed colours, the boost in ten steps, and the
  update limit under Options.
- Steam Input can also set the light bar, for example when switching windows
  with Alt+Tab. The plugin paints game controllers again every 5 seconds
  during a match (`repeat_seconds` of the device in the settings file; 0
  switches it off). Each of these writes also stops rumble, see above. Turning
  off Steam's light bar setting for the controller avoids both.

## Open work

- [x] Try in real matches over USB
- [ ] Try over Bluetooth
- [ ] Ask OpenRGB to send colours without touching rumble
