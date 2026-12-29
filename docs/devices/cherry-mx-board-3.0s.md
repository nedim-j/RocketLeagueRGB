# CHERRY MX BOARD 3.0S FL RGB

| | |
|---|---|
| Type | Keyboard, full size, per-key RGB |
| USB ID | `046a:0079` |
| Tried with | OpenRGB 1.0rc2 and 1.1 (Fedora 44), OpenRGB 1.1 (Windows) |
| Status | Tested in real matches |

## In OpenRGB

- OpenRGB names its lights "Keyboard LED 1" and so on, with a 6 × 21 matrix.
  The plugin knows its keys from a built-in table (`src/core/Layout.cpp`).
- It has a per-key mode named "Custom".
- OpenRGB (1.0rc2 and 1.1) lists this keyboard twice, once per USB interface. The plugin
  uses one entry and leaves the other alone.
- Finding the second entry can reset the keyboard's lighting. So the plugin
  waits until OpenRGB has found all devices, then sends everything again.

## Known problems

- OpenRGB 1.0rc2's driver doesn't wait for the keyboard's answer to each
  packet, and accepts any report as the answer. While you type, parts of a
  picture can get lost; the next picture fixes them.
- After a profile's hardware mode (such as "Static") had been on for minutes,
  the keyboard once ignored the switch to its custom mode at the start of a
  match, and stayed on its own lighting. Switching effects off and on quickly
  did the same. Likely cause: OpenRGB loses a mode request made while it is
  still sending the one before (see CLAUDE.md); the plugin now sets OpenRGB's
  flag that prevents this. It also sends the mode again with each picture for
  the first three seconds, and the first picture once more after a second.
- Its checksum uses a signed `char`. Whether this ever matters is unknown.

## Open work

- [ ] Fix the driver in OpenRGB: match replies to packets
- [ ] Fix the keyboard being listed twice
      ([OpenRGB #6017](https://gitlab.com/CalcProgrammer1/OpenRGB/-/issues/6017))
- [ ] Find out whether colour changes wear the keyboard's memory. Until then,
      the plugin keeps writes low: only changed pictures, at most 10 per second
      by default.

## More

- USB protocol and LED positions:
  [cherry-mx-board-3.0s-protocol.md](cherry-mx-board-3.0s-protocol.md)

CHERRY is a trademark of Cherry Europe GmbH. This project is not affiliated
with or endorsed by Cherry.
