"""Turns Rocket League events into lighting actions. No I/O in here."""
from __future__ import annotations

import math
import time
from dataclasses import dataclass
from typing import Any

BASE = "base"  # step colour meaning "whatever the base lighting is"


# LED numbers run down each column, then on to the next one.
ROWS, COLUMNS = 6, 21
# Read from the keyboard itself (command 0x07 returns its key map).
KEY_LEDS = {
    "function": list(range(12, 79, 6)),  # F1 to F12
    "digits": [61, *range(7, 56, 6)],  # 0 to 9
    "numpad": [113, 106, 112, 118, 105, 111, 117, 104, 110, 116],  # 0 to 9
}
GOAL_HALF_WIDTH = 893  # game units
CROSSBAR_MIN_FORCE = 300  # weaker ones are repeats of the same hit
CROSSBAR_GOAL_SECONDS = 2.0  # a goal this soon after a crossbar hit counts as off the bar

Color = str | tuple[str, ...]  # one colour for all keys, or one per LED


@dataclass(frozen=True)
class Step:
    color: Color
    seconds: float


@dataclass(frozen=True)
class Play:
    name: str
    steps: tuple[Step, ...]
    priority: int
    restart: bool = True  # False: ignored while the same effect is running


@dataclass(frozen=True)
class SetBase:
    color: Color


@dataclass(frozen=True)
class Restore:
    """Back to the user's own lighting."""


Action = Play | SetBase | Restore


def flash(name: str, color: str, times: int, seconds: float, priority: int,
          other: str = BASE) -> Play:
    return Play(name, (Step(color, seconds), Step(other, seconds)) * times, priority)


def _mix(color: str, other: str, amount: float) -> str:
    """amount 1 = color, 0 = other."""
    def channel(i: int) -> int:
        return round(int(color[i:i + 2], 16) * amount + int(other[i:i + 2], 16) * (1 - amount))
    return "".join(f"{channel(i):02X}" for i in (0, 2, 4))


def _per_led(color: Color) -> list[str]:
    return [color] * (ROWS * COLUMNS) if isinstance(color, str) else list(color)


def shockwave(color: str, background: Color, column: float,
              full_flash: bool = True) -> tuple[Step, ...]:
    """One full flash, then three waves running outwards from the top of a column."""
    behind_wave = _per_led(background)
    wave = []
    for radius in (3, 7, 11, 15, 19):
        frame = []
        for led in range(ROWS * COLUMNS):
            behind = radius - math.hypot(led // ROWS - column, led % ROWS)
            glow = 0.0 if behind < 0 else max(0.0, 1 - behind / 7)  # fading tail
            frame.append(_mix(color, behind_wave[led], glow))
        wave.append(Step(tuple(frame), 0.15))
    return (*[Step(color, 0.4)] * full_flash, *wave * 3)  # about 2.7 seconds


def _number(value: Any) -> float:
    return float(value) if isinstance(value, (int, float)) else 0.0


def _dict(value: Any) -> dict:
    return value if isinstance(value, dict) else {}


OFF = "000000"


def draw_boost(frame: list[str], leds: list[int], boost: float, color: str) -> None:
    lit = math.ceil(max(0.0, min(100.0, boost)) / 100 * len(leds))
    for i, led in enumerate(leds):
        frame[led] = color if i < lit else OFF


def draw_score(frame: list[str], leds: list[int], score: int, color: str, tens: str) -> None:
    """leds[n] is the key with digit n. From 10 on, the tens digit has its own colour."""
    for led in leds:
        frame[led] = OFF
    score = max(0, min(99, score))
    frame[leds[score % 10]] = color
    if score >= 10:
        frame[leds[score // 10]] = tens


class Engine:
    STAT_EFFECTS = {"save": "save", "epicsave": "save", "assist": "assist",
                    "demolish": "demo", "demolition": "demo"}

    def __init__(self, player: dict, colors: dict, enabled: dict):
        self.name = player.get("name", "").strip().casefold()
        self.primary_id = player.get("primary_id", "").strip().casefold()
        self.colors = colors
        self.enabled = enabled
        self._reset()

    def _reset(self) -> None:
        self.team: int | None = None
        self.base: Color | None = None
        self.boost = 0.0
        self.scores = {0: 0, 1: 0}
        self.demolished = False
        self.last_second: int | None = None
        self.crossbar: tuple[float, float] | None = None  # (time, column) of the last hit
        self.overtime = False
        self.in_goal_replay = False
        self.ended = False  # the game shows highlights after the match
        self.saved_replay = False
        self.guid = ""

    def _on(self, key: str) -> bool:
        return self.enabled.get(key, True)

    @property
    def _live(self) -> bool:
        return not (self.in_goal_replay or self.ended)

    def _is_me(self, player: Any) -> bool:
        player = _dict(player)
        pid = str(player.get("PrimaryId", "")).casefold()
        if self.primary_id and pid:
            return pid == self.primary_id
        return bool(self.name) and str(player.get("Name", "")).casefold() == self.name

    def _team_color(self, team: Any) -> str | None:
        return {0: self.colors["blue"], 1: self.colors["orange"]}.get(team)

    def handle(self, event: str, data: Any, now: float | None = None) -> list[Action]:
        self.now = time.monotonic() if now is None else now
        data = _dict(data)
        if event == "MatchDestroyed":
            self._reset()
            return [Restore()]
        if event == "ReplayCreated":
            self._reset()
            self.saved_replay = True
            return [Restore()]
        if event == "MatchCreated":
            self._reset()
        if self.saved_replay:
            return []
        guid = data.get("MatchGuid") or ""
        if guid and self.guid and guid != self.guid:  # missed the match change
            self._reset()
        self.guid = guid or self.guid
        handler = getattr(self, f"_on_{event}", None)
        actions = handler(data) if handler else []
        base = self._draw_base()
        if base is not None and base != self.base:
            self.base = base
            actions = [SetBase(base), *actions]
        return actions

    def _draw_base(self) -> Color | None:
        """The lighting between effects: team colour, boost bar and score."""
        team = self._team_color(self.team)
        if team is None:
            return None
        show_boost = self._on("boost")
        show_score = self._on("score")
        if not (self._on("team_base") or show_boost or show_score):
            return None
        dark = self.demolished or not self._on("team_base")
        background = OFF if dark else team
        if not (show_boost or show_score):
            return background
        frame = _per_led(background)
        if show_boost:
            draw_boost(frame, KEY_LEDS["function"], 0 if self.demolished else self.boost,
                       self.colors["boost"])
        if show_score:  # blue on the left, orange on the right, as in the game
            for team_num, keys in ((0, "digits"), (1, "numpad")):
                draw_score(frame, KEY_LEDS[keys], self.scores[team_num],
                           self._team_color(team_num), self.colors["score_tens"])
        return tuple(frame)

    def disconnected(self) -> list[Action]:
        self._reset()
        return [Restore()]

    # --- event handlers ---------------------------------------------------

    def _on_UpdateState(self, data: dict) -> list[Action]:
        players = data.get("Players")
        for player in players if isinstance(players, list) else []:
            if self._is_me(player):
                # Goals and stats carry no ID, so learn the current name here.
                self.name = str(player.get("Name", "")).casefold() or self.name
                if self._team_color(player.get("TeamNum")):
                    self.team = player["TeamNum"]
                if self._live:
                    # The game leaves out values that are zero or false.
                    self.boost = _number(player.get("Boost"))
                    if player.get("bDemolished") is True:
                        self.demolished = self._on("demolished")
                    elif player.get("bHasCar") is True:
                        self.demolished = False
                break
        game = _dict(data.get("Game"))
        teams = game.get("Teams")
        for team in teams if isinstance(teams, list) else []:
            team = _dict(team)
            if team.get("TeamNum") in (0, 1):
                self.scores[team["TeamNum"]] = int(_number(team.get("Score")))
        return self._check_overtime(game)

    def _on_ClockUpdatedSeconds(self, data: dict) -> list[Action]:
        actions = self._check_overtime(data)
        second = data.get("TimeSeconds")
        if (second in range(1, 11) and second != self.last_second and self._live
                and data.get("bOvertime") is not True and self._on("final_seconds")):
            color = self.colors["final_three" if second <= 3 else "final_seconds"]
            actions.append(Play("final_seconds", (Step(color, 0.3),), 1))
        self.last_second = second
        return actions

    def _check_overtime(self, data: dict) -> list[Action]:
        if data.get("bOvertime") is not True or self.overtime:
            return []
        self.overtime = True
        if not self._on("overtime"):
            return []
        return [flash("overtime", self.colors["overtime"], 3, 0.4, 2)]

    def _on_CountdownBegin(self, data: dict) -> list[Action]:
        self.in_goal_replay = self.ended = self.demolished = False
        if not self._on("countdown"):
            return []
        # The round starts exactly 4 seconds after this event.
        return [flash("countdown", self.colors["countdown"], 4, 0.5, 1)]

    def _on_RoundStarted(self, data: dict) -> list[Action]:
        self.in_goal_replay = self.ended = False
        if not self._on("countdown"):
            return []
        return [Play("go", (Step(self.colors["go"], 0.8),), 1)]

    def _on_CrossbarHit(self, data: dict) -> list[Action]:
        if not (self._live and self._on("crossbar")):
            return []
        if _number(data.get("ImpactForce")) < CROSSBAR_MIN_FORCE:
            return []
        location = _dict(data.get("BallLocation"))
        x, y = _number(location.get("X")), _number(location.get("Y"))
        # As seen by someone facing the goal that was hit.
        side = max(-1.0, min(1.0, x / GOAL_HALF_WIDTH)) * (-1 if y > 0 else 1)
        column = (COLUMNS - 1) / 2 * (1 + side)
        self.crossbar = (self.now, column)
        wave = shockwave(self.colors["crossbar"], self._draw_base() or OFF, column)
        return [Play("crossbar", wave, 2, restart=False)]

    def _on_GoalReplayStart(self, data: dict) -> list[Action]:
        self.in_goal_replay = True
        return []

    def _on_GoalReplayEnd(self, data: dict) -> list[Action]:
        self.in_goal_replay = False
        return []

    def _on_GoalScored(self, data: dict) -> list[Action]:
        if not (self._live and self._on("goal")):
            return []
        scorer = _dict(data.get("Scorer"))
        color = self._team_color(scorer.get("TeamNum"))
        if color is None:
            return []
        hit, self.crossbar = self.crossbar, None
        if (hit and self.now - hit[0] <= CROSSBAR_GOAL_SECONDS and self.team is not None
                and scorer.get("TeamNum") == self.team and self._on("crossbar")):
            # Off the bar and in: the crossbar waves go on, in green.
            wave = shockwave(self.colors["crossbar_goal"], self._draw_base() or OFF, hit[1],
                             full_flash=False)
            return [Play("crossbar_goal", wave, 3)]
        if self._is_me(scorer):
            return [flash("my_goal", self.colors["own_goal_scored"], 5, 0.25, 3, color)]
        # Black in between, so it also shows when it matches the base colour.
        return [flash("goal", color, 3, 0.35, 3, "000000")]

    def _on_StatfeedEvent(self, data: dict) -> list[Action]:
        if not self._live:
            return []
        stat = str(data.get("EventName", "")).replace(" ", "").casefold()
        effect = self.STAT_EFFECTS.get(stat)
        if effect is None:
            return []
        by_me = self._is_me(data.get("MainTarget"))
        if effect == "demo":
            victim = _dict(data.get("SecondaryTarget"))
            name = "demo" if by_me else "demolished" if self._is_me(victim) else None
            color = self._team_color(victim.get("TeamNum"))
            if name is None or color is None or not self._on(name):
                return []
            if name == "demolished":
                self.demolished = True  # dark until the car is back
            # In the colour of whoever was demolished; black in between, so it
            # also shows when that is the base colour.
            return [flash(name, color, 3, 0.25, 2, OFF)]
        if by_me and self._on(effect):
            return [flash(effect, self.colors[effect], 2, 0.25, 2)]
        return []

    def _on_MatchEnded(self, data: dict) -> list[Action]:
        self.ended = True
        winner = data.get("WinnerTeamNum")
        if self.team is None or winner not in (0, 1) or not self._on("match_end"):
            return []
        if winner == self.team:
            return [flash("win", self.colors["win"], 6, 0.4, 4)]
        return [Play("loss", (Step(self.colors["loss"], 4.0),), 4)]
