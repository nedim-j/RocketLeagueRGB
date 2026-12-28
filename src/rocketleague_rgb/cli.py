"""Command line: run the lighting, or set things up."""
from __future__ import annotations

import argparse
import asyncio
import json
import logging
import os
import signal
import sys
import time
from collections.abc import AsyncIterator
from pathlib import Path
from typing import TextIO

from . import __version__, config, game_setup
from .effects import Engine
from .keyboard import CherryKeyboard, PrintKeyboard
from .player import Player
from .stats_client import events, parse

log = logging.getLogger("rocketleague_rgb")

USER_TEMPLATE = """\
# RocketLeagueRGB: your settings. Everything not set here keeps its default;
# see all of them with: rocketleague-rgb defaults

[player]
# Shown in the log at the start of a match while empty.
primary_id = ""
"""


async def replay(path: Path, speed: float) -> AsyncIterator[tuple[str, dict] | None]:
    """Plays back a file made with --record (one JSON object per line)."""
    previous = None
    for line in path.read_text().splitlines():
        if not line.strip():
            continue
        message = json.loads(line)
        now = message.get("t", previous or 0)
        if previous is not None:
            await asyncio.sleep(max(0, now - previous) / speed)
        previous = now
        if (parsed := parse(message)) is not None:
            yield parsed
    await asyncio.sleep(3)  # let the last effect finish
    yield None
    await asyncio.sleep(0.5)


class Pump:
    """Feeds game events to the engine and its actions to the player."""

    def __init__(self, engine: Engine, player: Player, record: TextIO | None = None):
        self.engine, self.player, self.record = engine, player, record
        self.told: set[str] = set()

    def feed(self, item: tuple[str, dict] | None) -> None:
        if item is None:
            actions = self.engine.disconnected()
        else:
            event, data = item
            if self.record:
                line = {"t": time.time(), "Event": event, "Data": data}
                self.record.write(json.dumps(line) + "\n")
                self.record.flush()
            if event != "UpdateState":
                log.debug("event: %s", event)
            actions = self.engine.handle(event, data, time.monotonic())
            if event == "UpdateState":
                self._who_am_i(data)
        for action in actions:
            self.player.apply(action)

    def _who_am_i(self, data: dict) -> None:
        """Without a known player, list everyone once per match."""
        guid = str(data.get("MatchGuid", ""))
        players = data.get("Players")
        if self.engine.team is not None or guid in self.told or not isinstance(players, list):
            return
        listed = [f'{p.get("Name")} = "{p.get("PrimaryId")}"' for p in players
                  if isinstance(p, dict) and p.get("PrimaryId", "").split("|")[0] != "Unknown"]
        if listed:
            self.told.add(guid)
            log.warning("which player are you? Put your ID as player.primary_id into %s: %s",
                        config.user_config_path(), "; ".join(listed))


async def run(args: argparse.Namespace) -> None:
    settings = config.load(args.config)
    kb = settings["keyboard"]
    rgb = settings["openrgb"]
    keyboard = PrintKeyboard() if args.dry_run else CherryKeyboard(
        rgb["host"], rgb["port"], rgb["device"], kb["fallback_color"])
    engine = Engine(settings["player"], settings["colors"], settings["effects"])
    player = Player(keyboard, kb["max_writes_per_second"])
    game = settings["game"]
    source = (replay(args.replay, args.speed) if args.replay
              else events(game["host"], game["web_port"], game["tcp_port"]))
    record = args.record.open("a") if args.record else None
    pump = Pump(engine, player, record)

    async def feed() -> None:
        async for item in source:
            pump.feed(item)

    stop = asyncio.Event()
    for sig in (signal.SIGINT, signal.SIGTERM):
        asyncio.get_running_loop().add_signal_handler(sig, stop.set)
    tasks = [asyncio.create_task(player.run()), asyncio.create_task(feed()),
             asyncio.create_task(stop.wait())]
    try:
        done, _ = await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
        for task in done:
            task.result()  # surface crashes, so systemd restarts us
    finally:
        for task in tasks:
            task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)
        await player.shutdown()
        if record:
            record.close()


def setup(args: argparse.Namespace) -> int:
    ok = True
    path = config.user_config_path()
    if path.exists():
        print(f"Settings: {path} (kept)")
    else:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(USER_TEMPLATE)
        print(f"Settings: created {path}")

    settings_file = args.game_config or game_setup.find_settings()
    if settings_file is None:
        print("Stats API: Rocket League not found. Give the file with --game-config:\n"
              "  TAStatsAPI.ini in the game's Documents/My Games/Rocket League/TAGame/Config,\n"
              "  or DefaultStatsAPI.ini in the install folder under TAGame/Config.")
        ok = False
    elif game_setup.game_running():
        print("Stats API: close Rocket League first, it would overwrite the change.")
        ok = False
    else:
        print("Stats API:", game_setup.enable(settings_file, args.rate))

    node = CherryKeyboard.find_node()
    if node is None:
        print("Keyboard: no CHERRY MX BOARD 3.0S FL RGB found (only this one is supported).")
        ok = False
    elif not os.access(node, os.R_OK | os.W_OK):
        print(f"Keyboard: no access to {node}. Install the udev rule, see the README.")
        ok = False
    else:
        print(f"Keyboard: found at {node}")
    return 0 if ok else 1


def main(argv: list[str] | None = None) -> None:
    ap = argparse.ArgumentParser(prog="rocketleague-rgb",
                                 description="Rocket League match events as keyboard lighting.")
    ap.add_argument("--version", action="version", version=f"%(prog)s {__version__}")
    sub = ap.add_subparsers(dest="command")

    run_ap = sub.add_parser("run", help="show the effects (the default)")
    run_ap.add_argument("--config", type=Path, help="settings file instead of the usual one")
    run_ap.add_argument("--dry-run", action="store_true",
                        help="print colours in the terminal, leave the keyboard alone")
    run_ap.add_argument("--replay", type=Path, help="play a file made with --record")
    run_ap.add_argument("--speed", type=float, default=1.0, help="replay speed factor")
    run_ap.add_argument("--record", type=Path,
                        help="append all game messages to this file (contains player names)")
    run_ap.add_argument("-v", "--verbose", action="store_true")

    setup_ap = sub.add_parser("setup", help="create settings, switch on the game's Stats API")
    setup_ap.add_argument("--game-config", type=Path, help="TAStatsAPI.ini, if not found")
    setup_ap.add_argument("--rate", type=int, default=2,
                          help="updates per second from the game (default 2)")

    sub.add_parser("defaults", help="print all settings with their defaults")

    argv = sys.argv[1:] if argv is None else argv
    if not argv or argv[0] not in {*sub.choices, "-h", "--help", "--version"}:
        argv = ["run", *argv]  # "run" can be left out
    args = ap.parse_args(argv)
    if args.command == "setup":
        sys.exit(setup(args))
    if args.command == "defaults":
        print(config.defaults_text(), end="")
        return
    logging.basicConfig(level=logging.DEBUG if args.verbose else logging.INFO,
                        format="%(levelname)s %(name)s: %(message)s")
    logging.getLogger("websockets").setLevel(logging.WARNING)
    asyncio.run(run(args))
