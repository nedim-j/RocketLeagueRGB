# CHERRY MX BOARD 3.0S FL RGB: USB lighting protocol

These notes describe what RocketLeagueRGB uses. They build on
[OpenRGB's Cherry controller](https://gitlab.com/CalcProgrammer1/OpenRGB/-/tree/master/Controllers/CherryKeyboardController)
and [cherryrgb-rs](https://github.com/felfert/cherryrgb-rs), and were checked on a
keyboard with USB ID `046a:0079`. Use them at your own risk.

## Interface

The keyboard has two USB interfaces. Lighting uses the second one: its HID
report descriptor contains the vendor usage page `0xFF1C` (bytes `06 1c ff`).
Packets are 64-byte output reports with report ID `0x04`. The keyboard answers
each packet with a 64-byte input report on the same interface.

## Packet

| Byte | Meaning |
|---|---|
| 0 | Report ID, `0x04` |
| 1–2 | Checksum, little-endian: sum of bytes 3 to 63 |
| 3 | Command |
| 4.. | Data, depends on the command |

For the read commands `0x07` and `0x1B`, the checksum covers only the command
and the first four data bytes. With zero padding, that gives the same result.

### Confirmation

The reply echoes bytes 3 to 6 (command, length, offset). The same interface also
carries key presses (report `0x01`) and the CHERRY key (report `0x05`), so
**a reply only counts if it starts with `0x04` and bytes 3 to 6 match**.
OpenRGB 1.0rc2 takes any report as the reply, so with keys being pressed it can
send the next packet too early. RocketLeagueRGB waits for the matching reply and
sends again after 250 ms without one.

## Commands

| Command | Use | Data |
|---|---|---|
| `0x01` | Begin transaction | none |
| `0x02` | End transaction | none |
| `0x06` | Set mode | `09 00 00 55 00` mode, brightness (0–4), speed (0–4), direction, random, R, G, B |
| `0x07` | Read key map | length, offset (2 bytes), `00`: returns 3 bytes per LED |
| `0x0B` | Set per-key colours | length (≤ 56), offset (2 bytes), `00`, then RGB bytes |
| `0x1B` | Read key indexes | length, offset (2 bytes), `00` |

The mode for per-key colours is `0x08` (Custom). OpenRGB sends mode and colour
packets without begin and end, and so does RocketLeagueRGB.

## LED layout

There are 126 LEDs, numbered down each column of a 6 × 21 grid: LED = column × 6
+ row. The key map (command `0x07`) gives the HID key code for each LED as the
third byte. That's how these positions were found:

| Keys | LEDs |
|---|---|
| Esc | 0 |
| F1 to F12 | 12, 18, …, 78 |
| `1` to `9`, `0` | 7, 13, …, 55, 61 |
| Numpad `0` to `9` | 113, 106, 112, 118, 105, 111, 117, 104, 110, 116 |

## CHERRY key

The CHERRY logo key sends report `05 00 00 06 01` when pressed and
`05 00 00 06 02` when released, on the same interface. Linux ignores it.

## Unknowns

- Whether colour changes are written to permanent memory. Until that's known,
  RocketLeagueRGB writes at most 10 times per second (configurable) and only
  sends the parts of the picture that changed.
