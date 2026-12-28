import asyncio
import json
import os
import socket
import threading
import tomllib

import pytest
from websockets.asyncio.server import serve

from rocketleague_rgb.config import defaults_text
from rocketleague_rgb.effects import (
    KEY_LEDS,
    Engine,
    Play,
    Restore,
    SetBase,
    Step,
    flash,
)
from rocketleague_rgb.player import Player
from rocketleague_rgb.stats_client import JsonSplitter, events, parse

CONFIG = tomllib.loads(defaults_text())
C = CONFIG["colors"]
ME = {"Name": "Me", "Shortcut": 1, "TeamNum": 1}
FOE = {"Name": "Foe", "Shortcut": 2, "TeamNum": 0}


def state(team=1, overtime=False, guid="A"):
    return {"MatchGuid": guid, "Players": [FOE, {**ME, "TeamNum": team}],
            "Game": {"bOvertime": overtime}}


@pytest.fixture
def engine():
    return Engine({"name": "me"}, C, {"boost": False, "score": False})


@pytest.fixture
def in_match(engine):
    engine.handle("UpdateState", state())
    return engine


def names(actions):
    return [a.name if isinstance(a, Play) else type(a).__name__ for a in actions]


def test_base_is_set_once_and_follows_team(engine):
    assert engine.handle("UpdateState", state()) == [SetBase(C["orange"])]
    assert engine.handle("UpdateState", state()) == []
    assert engine.handle("UpdateState", state(team=0)) == [SetBase(C["blue"])]


def test_primary_id_wins_over_name():
    e = Engine({"name": "foe", "primary_id": "Steam|1|0"}, C, {"boost": False, "score": False})
    players = [{**FOE, "PrimaryId": "Steam|2|0"}, {**ME, "PrimaryId": "Steam|1|0"}]
    assert e.handle("UpdateState", {"Players": players}) == [SetBase(C["orange"])]


def test_id_only_learns_name_for_goals():
    e = Engine({"primary_id": "Steam|1|0"}, C, {})
    e.handle("UpdateState", {"Players": [{**ME, "PrimaryId": "Steam|1|0"}]})
    assert names(e.handle("GoalScored", {"Scorer": ME})) == ["my_goal"]
    assert names(e.handle("GoalScored", {"Scorer": FOE})) == ["goal"]


def test_goals(in_match):
    assert names(in_match.handle("GoalScored", {"Scorer": ME})) == ["my_goal"]
    (goal,) = in_match.handle("GoalScored", {"Scorer": FOE})
    assert goal.name == "goal" and goal.steps[0].color == C["blue"]


def test_goal_replay_does_not_repeat_effects(in_match):
    in_match.handle("GoalReplayStart", {})
    assert in_match.handle("GoalScored", {"Scorer": ME}) == []
    assert in_match.handle("StatfeedEvent", {"EventName": "Save", "MainTarget": ME}) == []
    in_match.handle("GoalReplayEnd", {})
    assert in_match.handle("GoalScored", {"Scorer": ME}) != []


@pytest.mark.parametrize("stat,main,second,expected", [
    ("Save", ME, None, ["save"]), ("EpicSave", ME, None, ["save"]),
    ("Assist", ME, None, ["assist"]), ("Demolish", ME, FOE, ["demo"]),
    ("Demolish", FOE, ME, ["SetBase", "demolished"]), ("Save", FOE, None, []),
    ("Shot", ME, None, []),
])
def test_stats(in_match, stat, main, second, expected):
    data = {"EventName": stat, "MainTarget": main, "SecondaryTarget": second}
    assert names(in_match.handle("StatfeedEvent", data)) == expected


def test_match_flow(in_match):
    assert names(in_match.handle("CountdownBegin", {})) == ["countdown"]
    assert names(in_match.handle("RoundStarted", {})) == ["go"]
    assert names(in_match.handle("ClockUpdatedSeconds", {"bOvertime": True})) == ["overtime"]
    assert in_match.handle("UpdateState", state(overtime=True)) == []
    assert names(in_match.handle("MatchEnded", {"WinnerTeamNum": 1})) == ["win"]
    assert names(in_match.handle("MatchEnded", {"WinnerTeamNum": 0})) == ["loss"]
    assert in_match.handle("MatchDestroyed", {}) == [Restore()]
    assert in_match.handle("UpdateState", state()) == [SetBase(C["orange"])]


def hit(x=0, y=-5000, force=2000):
    return {"BallLocation": {"X": x, "Y": y, "Z": 600}, "ImpactForce": force}


def test_countdown_fills_the_four_seconds(in_match):
    (countdown,) = in_match.handle("CountdownBegin", {})
    assert sum(s.seconds for s in countdown.steps) == 4
    assert [s.color for s in countdown.steps].count(C["countdown"]) == 4


def test_crossbar_ignores_repeats_replays_and_highlights(in_match):
    assert names(in_match.handle("CrossbarHit", hit())) == ["crossbar"]
    assert in_match.handle("CrossbarHit", hit(force=150)) == []
    in_match.handle("GoalReplayStart", {})
    assert in_match.handle("CrossbarHit", hit()) == []
    in_match.handle("GoalReplayEnd", {})
    in_match.handle("MatchEnded", {"WinnerTeamNum": 1})
    assert in_match.handle("CrossbarHit", hit()) == []
    assert in_match.handle("GoalScored", {"Scorer": ME}) == []
    in_match.handle("CountdownBegin", {})
    assert names(in_match.handle("CrossbarHit", hit())) == ["crossbar"]


def test_crossbar_wave_starts_at_the_impact(in_match):
    def brightest(x, y):
        (play,) = in_match.handle("CrossbarHit", hit(x, y))
        frame = play.steps[1].color
        assert len(frame) == 126
        lit = [i // 6 for i, c in enumerate(frame) if c != C["orange"]]
        return sum(lit) / len(lit)
    assert brightest(-900, -5000) < 4 and brightest(900, -5000) > 16
    assert brightest(-900, 5000) > 16 and 9 < brightest(0, 5000) < 11


def test_new_match_guid_resets(in_match):
    in_match.handle("ClockUpdatedSeconds", {"bOvertime": True})
    assert names(in_match.handle("UpdateState", state(overtime=True, guid="B"))) == \
        ["SetBase", "overtime"]


def keys(frame, group):
    return [frame[led] for led in KEY_LEDS[group]]


@pytest.fixture
def board():
    return Engine({"name": "me"}, C, {})


def tick(engine, boost=None, scores=(0, 0), **me):
    player = {**ME, "bHasCar": True, **({"Boost": boost} if boost else {}), **me}
    game = {"Teams": [{"TeamNum": i, "Score": n} for i, n in enumerate(scores)]}
    engine.handle("UpdateState", {"Players": [player], "Game": game})
    return engine.base


@pytest.mark.parametrize("boost,lit", [(None, 0), (1, 1), (33, 4), (50, 6), (99, 12), (100, 12)])
def test_boost_bar(board, boost, lit):
    assert keys(tick(board, boost), "function") == [C["boost"]] * lit + ["000000"] * (12 - lit)


def test_score_keys(board):
    frame = tick(board, scores=(3, 12))
    assert {i: c for i, c in enumerate(keys(frame, "digits")) if c != "000000"} == \
        {3: C["blue"]}
    assert {i: c for i, c in enumerate(keys(frame, "numpad")) if c != "000000"} == \
        {1: C["score_tens"], 2: C["orange"]}
    assert frame[100] == C["orange"]


def test_base_only_changes_when_something_visible_changes(board):
    tick(board, 50)
    state = {"Players": [{**ME, "bHasCar": True, "Boost": 49}], "Game": {}}
    assert board.handle("UpdateState", state) == []


def test_dark_while_demolished(board):
    tick(board, 50)
    data = {"EventName": "Demolish", "MainTarget": FOE, "SecondaryTarget": ME}
    assert names(board.handle("StatfeedEvent", data)) == ["SetBase", "demolished"]
    assert tick(board, bHasCar=False)[100] == "000000"
    assert tick(board, bDemolished=True)[100] == "000000"
    assert tick(board, 33)[100] == C["orange"]


def test_demolition_flashes_in_the_victims_colour(in_match):
    def demo(main, second):
        data = {"EventName": "Demolish", "MainTarget": main, "SecondaryTarget": second}
        return in_match.handle("StatfeedEvent", data)
    assert demo(ME, FOE)[-1].steps[0].color == C["blue"]
    assert demo(FOE, ME)[-1].steps[0].color == C["orange"]
    assert demo(FOE, {"Name": "Mate", "TeamNum": 1}) == [] == demo(ME, None)


def test_goal_off_the_crossbar(in_match):
    def goal_after_hit(seconds, scorer):
        in_match.handle("CrossbarHit", {**hit(x=-893), "ImpactForce": 2000}, now=100)
        in_match.handle("BallHit", {}, now=100.1)
        return in_match.handle("GoalScored", {"Scorer": scorer}, now=100 + seconds)
    (play,) = goal_after_hit(0.5, ME)
    assert play.name == "crossbar_goal" and play.priority == 3 and len(play.steps) == 15
    lit = [i // 6 for i, c in enumerate(play.steps[1].color) if c != C["orange"]]
    assert C["crossbar_goal"] in play.steps[1].color and max(lit) < 10
    assert names(goal_after_hit(3, ME)) == ["my_goal"]
    assert names(goal_after_hit(0.5, FOE)) == ["goal"]
    assert names(in_match.handle("GoalScored", {"Scorer": ME}, now=100.5)) == ["my_goal"]


def test_crossbar_is_one_flash_then_three_waves(in_match):
    (play,) = in_match.handle("CrossbarHit", hit())
    flash_step, *waves = play.steps
    assert flash_step.color == C["crossbar"]
    assert C["crossbar"] not in [s.color for s in waves]
    assert len(waves) == 15 and waves[:5] == waves[5:10] == waves[10:]


def test_final_seconds(in_match):
    def clock(second, **k):
        return in_match.handle("ClockUpdatedSeconds", {"TimeSeconds": second, **k})
    assert clock(11) == clock(0) == []
    (ten,), (three,) = clock(10), clock(3)
    assert (ten.steps[0].color, three.steps[0].color) == (C["final_seconds"], C["final_three"])
    assert clock(3) == []
    assert names(clock(5, bOvertime=True)) == ["overtime"]


def test_overlays_without_team_colour():
    e = Engine({"name": "me"}, C, {"team_base": False})
    assert keys(tick(e, 100), "function")[0] == C["boost"] and e.base[100] == "000000"
    off = {"team_base": False, "boost": False, "score": False}
    assert tick(Engine({"name": "me"}, C, off)) is None


def test_saved_replay_is_ignored(in_match):
    assert in_match.handle("ReplayCreated", {}) == [Restore()]
    assert in_match.handle("UpdateState", state()) == []
    in_match.handle("MatchDestroyed", {})
    assert in_match.handle("UpdateState", state()) != []


@pytest.mark.parametrize("event", ["UpdateState", "GoalScored", "StatfeedEvent", "MatchEnded",
                                   "ClockUpdatedSeconds", "CrossbarHit", "Unknown", "", "__init__"])
@pytest.mark.parametrize("data", [None, {}, [], {"Players": None, "Game": 3},
                                  {"Players": [None, 1]}, {"Scorer": "x", "MainTarget": []}])
def test_bad_input_is_harmless(engine, event, data):
    assert engine.handle(event, data) == []


def test_disabled_effects():
    e = Engine({"name": "me"}, C, {k: False for k in CONFIG["effects"]})
    for event, data in [("UpdateState", state(overtime=True)), ("GoalScored", {"Scorer": ME}),
                        ("CountdownBegin", {}), ("MatchEnded", {"WinnerTeamNum": 1}),
                        ("StatfeedEvent", {"EventName": "Save", "MainTarget": ME})]:
        assert e.handle(event, data) == []


def test_parse():
    assert parse('{"Event":"A","Data":{"x":1}}') == ("A", {"x": 1})
    assert parse({"Event": "A", "Data": '{"x":1}'}) == ("A", {"x": 1})
    assert parse('{"Event":"A"}') == ("A", {})
    for bad in ("nope", "[]", "3", '{"Data":{}}', '{"Event":1}', '{"Event":"A","Data":[1]}'):
        assert parse(bad) is None


def test_tcp_splitter_any_chunking():
    messages = [{"Event": "A", "Data": {"n": 'br}ace "q" \\ é'}}, {"Event": "B", "Data": {}}]
    raw = "\r\n".join(json.dumps(m, ensure_ascii=False) for m in messages).encode()
    for size in (1, 2, 7, 1000):
        s = JsonSplitter()
        got = [m for i in range(0, len(raw), size) for m in s.feed(raw[i:i + size])]
        assert got == messages


class FakeKeyboard:
    def __init__(self):
        self.log, self.fail = [], False

    def show(self, color):
        if self.fail:
            raise OSError("down")
        self.log.append(color)

    def restore(self):
        self.show(None)


def play(script, rate=1000):
    async def go():
        kb = FakeKeyboard()
        p = Player(kb, rate)
        task = asyncio.create_task(p.run())
        await script(p, kb)
        task.cancel()
        await asyncio.gather(task, return_exceptions=True)
        await p.shutdown()
        return kb.log
    return asyncio.run(go())


def test_player_effect_then_base_then_restore():
    async def script(p, kb):
        p.apply(SetBase("B"))
        await asyncio.sleep(0.03)
        p.apply(flash("x", "F", 2, 0.02, 1))
        await asyncio.sleep(0.2)
    assert play(script) == ["B", "F", "B", "F", "B", None]


def test_player_no_write_without_a_match():
    async def script(p, kb):
        await asyncio.sleep(0.03)
    assert play(script) == []


def test_player_priority():
    async def script(p, kb):
        p.apply(Play("big", (Step("G", 0.05),), 3))
        await asyncio.sleep(0.02)
        p.apply(Play("small", (Step("S", 0.05),), 1))
        await asyncio.sleep(0.1)
        p.apply(Play("small", (Step("S", 5),), 1))
        await asyncio.sleep(0.02)
        p.apply(Play("next", (Step("N", 0.02),), 1))
        await asyncio.sleep(0.05)
    assert play(script) == ["G", None, "S", "N", None]


def test_player_no_restart_while_running():
    async def script(p, kb):
        wave = Play("w", (Step("1", 0.03), Step("2", 0.03)), 1, restart=False)
        p.apply(wave)
        await asyncio.sleep(0.045)
        p.apply(wave)
        await asyncio.sleep(0.1)
    assert play(script) == ["1", "2", None]


def test_player_rate_limit():
    async def script(p, kb):
        p.apply(flash("x", "F", 50, 0.001, 1, "0"))
        await asyncio.sleep(0.5)
        assert len(kb.log) <= 11
    play(script, rate=20)


def test_player_survives_openrgb_outage():
    async def script(p, kb):
        kb.fail = True
        p.apply(SetBase("B"))
        await asyncio.sleep(0.03)
        kb.fail = False
        p.apply(SetBase("C"))
        await asyncio.sleep(0.03)
    assert play(script) == ["C", None]


async def collect(web_port, tcp_port, count):
    got = []
    async with asyncio.timeout(10):
        async for item in events("127.0.0.1", web_port, tcp_port, retry=0.05):
            got.append(item)
            if len(got) == count:
                return got


def test_websocket_disconnect_and_reconnect():
    async def go():
        async def handler(ws):
            await ws.send('{"Event":"A","Data":{}}')
        async with serve(handler, "127.0.0.1", 0) as server:
            port = server.sockets[0].getsockname()[1]
            assert await collect(port, 0, 4) == [("A", {}), None] * 2
    asyncio.run(go())


def test_tcp_fallback():
    async def go():
        async def handler(reader, writer):
            writer.write(b'{"Event":"A","Data":{}}{"Event":"B","Data":{}}')
            await writer.drain()
            writer.close()
        async with await asyncio.start_server(handler, "127.0.0.1", 0) as server:
            port = server.sockets[0].getsockname()[1]
            # The same port as WebSocket fails the handshake, then TCP is used.
            assert await collect(port, port, 3) == [("A", {}), ("B", {}), None]
    asyncio.run(go())


class FakeFirmware:
    """Answers like the keyboard, mixes in key presses, can swallow packets."""

    def __init__(self, drop=()):
        self.host, self.usb = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        self.drop, self.count = set(drop), 0
        self.mode, self.leds, self.log = None, bytearray(378), []
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        while packet := self.usb.recv(64):
            assert int.from_bytes(packet[1:3], "little") == sum(packet[3:])
            self.usb.send(bytes([1, 0, 8]) + bytes(13))  # someone is typing
            self.count += 1
            if self.count in self.drop:
                continue
            self.log.append(packet[3])
            if packet[3] == 6:
                self.mode = packet[9:17]
            else:
                start = int.from_bytes(packet[5:7], "little")
                self.leds[start:start + packet[4]] = packet[8:8 + packet[4]]
            self.usb.send(packet)


@pytest.fixture
def cherry(monkeypatch):
    from rocketleague_rgb.keyboard import CherryKeyboard

    def make(own, drop=()):
        kb, fw = CherryKeyboard("h", 1, "x", "FFFFFF"), FakeFirmware(drop)
        kb.ACK_SECONDS = 0.05
        monkeypatch.setattr(kb, "_open", lambda: os.dup(fw.host.fileno()))
        monkeypatch.setattr(kb, "_ask_openrgb", lambda: own)
        return kb, fw
    return make


STATIC = (bytes([3, 4, 0, 0, 0, 155, 60, 4]), None)


def test_keyboard_sends_only_changes_and_restores(cherry):
    kb, fw = cherry(STATIC)
    kb.show("FF0000")
    assert fw.log == [6] + [11] * 7 and fw.leds == b"\xff\0\0" * 126 and fw.mode[0] == 8
    frame = ["FF0000"] * 126
    frame[0] = "00FF00"
    fw.log.clear()
    kb.show(tuple(frame))
    assert fw.log == [11] and fw.leds[:6] == bytes.fromhex("00FF00FF0000")
    kb.restore()
    assert fw.mode == STATIC[0] and kb.fd is None


def test_keyboard_repeats_lost_packets(cherry):
    kb, fw = cherry(STATIC, drop=(1, 4, 5))
    kb.show("0000FF")
    assert fw.leds == b"\0\0\xff" * 126 and kb.retries == 3


def test_keyboard_gives_up_and_recovers(cherry):
    kb, fw = cherry(STATIC, drop=range(1, 5))
    with pytest.raises(OSError):
        kb.show("0000FF")
    kb.show("0000FF")
    assert fw.leds == b"\0\0\xff" * 126


def test_keyboard_restores_per_key_lighting(cherry):
    own = bytes(range(126)) * 3
    kb, fw = cherry((bytes([8, 4, 0, 0, 0, 0, 0, 0]), own))
    kb.show("FFFFFF")
    kb.restore()
    assert bytes(fw.leds) == own and fw.mode[0] == 8
