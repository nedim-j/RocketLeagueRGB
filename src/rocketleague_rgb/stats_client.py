"""Reads the local Rocket League Stats API (WebSocket, or plain TCP as fallback)."""
from __future__ import annotations

import asyncio
import json
import logging
from collections.abc import AsyncIterator
from typing import Any

from websockets.asyncio.client import connect
from websockets.exceptions import ConnectionClosed, WebSocketException

log = logging.getLogger(__name__)
MAX_BUFFER = 4 * 1024 * 1024


def parse(message: Any) -> tuple[str, dict] | None:
    """One decoded or raw message -> (event, data), or None if it is not one."""
    try:
        if isinstance(message, (str, bytes)):
            message = json.loads(message)
        event, data = message["Event"], message.get("Data") or {}
        if isinstance(data, str):  # payload may itself be JSON text
            data = json.loads(data)
    except (ValueError, KeyError, TypeError, AttributeError):
        return None
    if not isinstance(event, str) or not isinstance(data, dict):
        return None
    return event, data


class JsonSplitter:
    """Splits a TCP stream of back-to-back JSON objects."""

    def __init__(self) -> None:
        self.buffer = b""

    def feed(self, chunk: bytes) -> list[Any]:
        self.buffer += chunk
        found, start, depth, in_string, escaped = [], None, 0, False, False
        end = 0
        for i, c in enumerate(self.buffer):
            if start is None:
                if c == 0x7B:  # {
                    start, depth = i, 1
                continue
            if in_string:
                if escaped:
                    escaped = False
                elif c == 0x5C:  # backslash
                    escaped = True
                elif c == 0x22:
                    in_string = False
            elif c == 0x22:
                in_string = True
            elif c == 0x7B:
                depth += 1
            elif c == 0x7D:
                depth -= 1
                if depth == 0:
                    try:
                        found.append(json.loads(self.buffer[start:i + 1]))
                    except ValueError:
                        log.debug("skipped malformed message")
                    start, end = None, i + 1
        self.buffer = self.buffer[end:] if start is not None else b""
        if len(self.buffer) > MAX_BUFFER:
            self.buffer = b""
        return found


async def _websocket(host: str, port: int) -> AsyncIterator[Any]:
    async with connect(f"ws://{host}:{port}", proxy=None, open_timeout=5,
                       ping_interval=None) as ws:
        log.info("connected to Rocket League (WebSocket)")
        try:
            async for message in ws:
                yield message
        except ConnectionClosed:
            return


async def _tcp(host: str, port: int) -> AsyncIterator[Any]:
    reader, writer = await asyncio.wait_for(asyncio.open_connection(host, port), 5)
    log.info("connected to Rocket League (TCP)")
    splitter = JsonSplitter()
    try:
        while chunk := await reader.read(65536):
            for message in splitter.feed(chunk):
                yield message
    finally:
        writer.close()


async def events(host: str, web_port: int, tcp_port: int,
                 retry: float = 3.0) -> AsyncIterator[tuple[str, dict] | None]:
    """Yields (event, data) forever, and None each time a connection is lost."""
    while True:
        for source, port in ((_websocket, web_port), (_tcp, tcp_port)):
            if not port:
                continue
            got_message = False
            try:
                async for message in source(host, port):
                    if (parsed := parse(message)) is not None:
                        got_message = True
                        yield parsed
            except (OSError, TimeoutError, WebSocketException) as e:
                log.debug("%s: %s", source.__name__, e)
            if got_message:
                log.info("connection to Rocket League lost")
                yield None
                break
        await asyncio.sleep(retry)
