"""Keyboard back ends: the real keyboard, and a printing one for dry runs."""
from __future__ import annotations

import logging
import os
import select
import time
from pathlib import Path

from .effects import COLUMNS, ROWS, Color

log = logging.getLogger(__name__)


class PrintKeyboard:
    @staticmethod
    def _block(color: str) -> str:
        r, g, b = (int(color[i:i + 2], 16) for i in (0, 2, 4))
        return f"\x1b[48;2;{r};{g};{b}m  \x1b[0m"

    def show(self, color: Color) -> None:
        if isinstance(color, str):
            print(self._block(color) * 3, "#" + color, flush=True)
            return
        for row in range(ROWS):
            print("".join(self._block(color[column * ROWS + row]) for column in range(COLUMNS)))
        print(flush=True)

    def restore(self) -> None:
        print("[own lighting]", flush=True)


class CherryKeyboard:
    """Writes straight to the MX Board 3.0S.

    OpenRGB is only asked which lighting the user has set, never told about ours.
    It accepts any report, even a key press, as confirmation of a packet, so parts
    of a picture can get lost while typing. Here each packet must be confirmed.
    """
    HID_ID = "0000046A:00000079"
    VENDOR_PAGE = bytes.fromhex("061cff")
    SET_MODE, SET_COLORS = 0x06, 0x0B
    CUSTOM = 0x08
    CHUNK = 56
    ACK_SECONDS, ATTEMPTS = 0.25, 4

    def __init__(self, host: str, port: int, device: str, fallback: str):
        """fallback: colour to go back to when OpenRGB cannot be asked."""
        self.host, self.port, self.device_name = host, port, device
        self.fallback = bytes([3, 4, 0, 0, 0, *bytes.fromhex(fallback)])  # static colour
        self.fd: int | None = None
        self.sent: bytes | None = None  # colours on the keyboard; None = unknown
        self.own = None  # the user's lighting: (mode bytes, colours or None)
        self.retries = 0

    # --- USB --------------------------------------------------------------

    @classmethod
    def find_node(cls, sysfs: Path = Path("/sys/class/hidraw")) -> str | None:
        """The keyboard's lighting interface, e.g. /dev/hidraw3."""
        if not sysfs.exists():
            return None
        for node in sorted(sysfs.iterdir()):
            try:
                if (cls.HID_ID in (node / "device/uevent").read_text() and cls.VENDOR_PAGE
                        in (node / "device/report_descriptor").read_bytes()):
                    return f"/dev/{node.name}"
            except OSError:
                continue
        return None

    def _open(self) -> int:
        node = self.find_node()
        if node is None:
            raise OSError("Cherry keyboard not found")
        return os.open(node, os.O_RDWR | os.O_NONBLOCK)

    def _close(self) -> None:
        if self.fd is not None:
            os.close(self.fd)
        self.fd, self.sent = None, None

    def _send(self, command: int, data: bytes) -> None:
        body = bytes([command]) + data
        packet = (b"\x04" + sum(body).to_bytes(2, "little") + body).ljust(64, b"\0")
        for _ in range(self.ATTEMPTS):
            while select.select([self.fd], [], [], 0)[0]:
                os.read(self.fd, 64)  # old reports
            os.write(self.fd, packet)
            end = time.monotonic() + self.ACK_SECONDS
            while (left := end - time.monotonic()) > 0:
                if select.select([self.fd], [], [], left)[0]:
                    # command, size and offset must match; key presses do not
                    reply = os.read(self.fd, 64)
                    if reply[:1] == b"\x04" and reply[3:7] == packet[3:7]:
                        return
            self.retries += 1
        raise OSError("keyboard does not confirm")

    def _set_mode(self, settings: bytes) -> None:
        """settings: mode, brightness, speed, direction, random, red, green, blue"""
        self._send(self.SET_MODE, b"\x09\x00\x00\x55\x00" + settings)

    def _set_colors(self, colors: bytes) -> None:
        for start in range(0, len(colors), self.CHUNK):
            chunk = colors[start:start + self.CHUNK]
            if self.sent is None or self.sent[start:start + self.CHUNK] != chunk:
                self._send(self.SET_COLORS,
                           bytes([len(chunk)]) + start.to_bytes(2, "little") + b"\0" + chunk)
        self.sent = colors

    # --- used by the player -------------------------------------------------

    def _ask_openrgb(self) -> tuple[bytes, bytes | None]:
        from openrgb import OpenRGBClient
        client = OpenRGBClient(self.host, self.port, "RocketLeagueRGB")
        try:
            # OpenRGB lists this keyboard twice (issue #6017); the first one counts.
            matches = client.get_devices_by_name(self.device_name, exact=False)
            if not matches:
                raise RuntimeError(f"no OpenRGB device matching {self.device_name!r}")
            device = matches[0]
            mode = device.modes[device.active_mode]
            color = mode.colors[0] if mode.colors else None
            settings = bytes([
                mode.value, 4 if mode.brightness is None else mode.brightness, mode.speed or 0, 0,
                getattr(mode.color_mode, "name", "") == "RANDOM",
                *((color.red, color.green, color.blue) if color else (0, 0, 0))])
            colors = None
            if mode.value == self.CUSTOM:
                colors = b"".join(bytes((c.red, c.green, c.blue)) for c in device.colors)
            return settings, colors
        finally:
            client.disconnect()

    def _own_lighting(self) -> tuple[bytes, bytes | None]:
        try:
            return self._ask_openrgb()
        except Exception as e:  # OpenRGB not running, or device not found
            log.warning("cannot ask OpenRGB for your lighting (%s), will go back to #%s after "
                        "the match", e or type(e).__name__, self.fallback[5:].hex().upper())
            return self.fallback, None

    def show(self, color: Color) -> None:
        if self.own is None:
            self.own = self._own_lighting()
        colors = bytes.fromhex(color * (ROWS * COLUMNS) if isinstance(color, str)
                               else "".join(color))
        if len(colors) != ROWS * COLUMNS * 3:
            raise ValueError("wrong number of LEDs")
        try:
            if self.fd is None:
                self.fd = self._open()
            if self.sent is None:
                self._set_mode(bytes([self.CUSTOM, 4, 0, 0, 0, 0, 0, 0]))
            self._set_colors(colors)
        except OSError:
            self._close()  # everything is sent again after a replug
            raise

    def restore(self) -> None:
        if self.own is None:
            return
        try:
            if self.fd is None:
                self.fd = self._open()
            settings, colors = self.own
            self._set_mode(settings)
            if colors is not None:
                self.sent = None
                self._set_colors(colors)
            self.own = None
            if self.retries:
                log.info("%d packets had to be sent again", self.retries)
                self.retries = 0
        finally:
            self._close()
