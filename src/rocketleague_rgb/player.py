"""Plays lighting actions one at a time, with as few keyboard writes as possible."""
from __future__ import annotations

import asyncio
import contextlib
import logging
import time
from typing import Protocol

from .effects import BASE, Action, Color, Play, Restore, SetBase, Step

log = logging.getLogger(__name__)
RETRY_SECONDS = 5.0


class Keyboard(Protocol):
    def show(self, color: Color) -> None: ...
    def restore(self) -> None: ...


class Player:
    def __init__(self, keyboard: Keyboard, max_writes_per_second: float = 5):
        self.keyboard = keyboard
        self.min_interval = 1 / max_writes_per_second
        self.base: str | None = None  # None = the user's own lighting
        self.effect: Play | None = None
        self.steps: list[Step] = []
        self.shown: Color | None = None
        self.writes = 0
        self._last_write = float("-inf")
        self._wake = asyncio.Event()

    def apply(self, action: Action) -> None:
        if isinstance(action, Play):
            if self.effect and self.effect.priority > action.priority:
                return
            if self.effect and self.effect.name == action.name and not action.restart:
                return
            log.info("effect: %s", action.name)
            self.effect, self.steps = action, list(action.steps)
        elif isinstance(action, SetBase):
            self.base = action.color
            if self.effect:  # picked up when the effect is over
                return
        elif isinstance(action, Restore):
            self.base, self.effect, self.steps = None, None, []
        self._wake.set()

    async def run(self) -> None:
        while True:
            self._wake.clear()
            start = time.monotonic()
            if self.steps:
                step = self.steps.pop(0)
                target = self.base if step.color == BASE else step.color
                hold: float | None = step.seconds
            else:
                self.effect, target, hold = None, self.base, None
            if not await self._write(target) and hold is None:
                hold = RETRY_SECONDS
            elif hold is not None:  # keep the beat: writing takes time too
                hold = max(0, hold - (time.monotonic() - start))
            with contextlib.suppress(TimeoutError):
                await asyncio.wait_for(self._wake.wait(), hold)

    async def _write(self, target: Color | None) -> bool:
        if target == self.shown:
            return True
        await asyncio.sleep(max(0, self._last_write + self.min_interval - time.monotonic()))
        self._last_write = time.monotonic()
        try:
            if target is None:
                await asyncio.to_thread(self.keyboard.restore)
            else:
                await asyncio.to_thread(self.keyboard.show, target)
        except Exception as e:  # OpenRGB may be stopped or restarted at any time
            log.warning("keyboard not reachable: %s", e or type(e).__name__)
            return False
        self.shown = target
        self.writes += 1
        if target is None:
            log.info("own lighting restored, %d LED writes since last time", self.writes)
            self.writes = 0
        return True

    async def shutdown(self) -> None:
        """Call after run() was cancelled."""
        await self._write(None)
