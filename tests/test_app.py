"""Settings, game setup and the whole program on a recorded match."""
import json
import logging
from pathlib import Path

import pytest

from rocketleague_rgb import cli, config, game_setup
from rocketleague_rgb.effects import Engine
from rocketleague_rgb.keyboard import CherryKeyboard

DATA = Path(__file__).parent / "data"
ME = "Steam|76561190000000001|0"


def test_defaults_are_valid():
    settings = config.load(Path("/nonexistent"))
    assert settings["colors"]["blue"] == "0040FF" and settings["effects"]["boost"] is True


def test_user_settings_override_defaults(tmp_path):
    path = tmp_path / "c.toml"
    path.write_text('[colors]\nblue = "00ff00"\n[effects]\nboost = false\n')
    settings = config.load(path)
    assert settings["colors"]["blue"] == "00FF00" and settings["effects"]["boost"] is False
    assert settings["colors"]["orange"] == "FF5000"


@pytest.mark.parametrize("text", ['[colors]\nblue = "nope"\n', '[colours]\n',
                                  "[effects]\nboost = 1\n", "[effects\n",
                                  '[keyboard]\nfallback_color = "#FFF"\n'])
def test_bad_settings_are_explained(tmp_path, text):
    path = tmp_path / "c.toml"
    path.write_text(text)
    with pytest.raises(SystemExit, match=str(path)):
        config.load(path)


INI = "[TAGame.MatchStatsExporter_TA]\r\nPort=49123\r\nWebPort=49124\r\nPacketSendRate=0\r\n"


def make_steam(home: Path, prefix: bool = True) -> Path:
    root = home / ".local/share/Steam"
    other = home / "games"
    (root / "steamapps").mkdir(parents=True)
    (root / "steamapps/libraryfolders.vdf").write_text(
        f'"libraryfolders"\n{{\n "0" {{ "path" "{root}" }}\n "1" {{ "path" "{other}" }}\n}}\n')
    install = other / game_setup.INSTALL_FILE
    install.parent.mkdir(parents=True)
    install.write_bytes(INI.encode())
    if not prefix:
        return install
    user = other / game_setup.PREFIX_FILE
    user.parent.mkdir(parents=True)
    user.write_bytes(INI.encode())
    return user


@pytest.mark.parametrize("prefix", [True, False])
def test_finds_the_file_the_game_reads(tmp_path, prefix):
    expected = make_steam(tmp_path, prefix)
    assert game_setup.find_settings(tmp_path) == expected
    assert game_setup.find_settings(tmp_path / "nobody") is None


def test_enable_keeps_backup_and_line_endings(tmp_path):
    path = make_steam(tmp_path)
    assert "switched on" in game_setup.enable(path, 2)
    assert path.read_bytes() == INI.replace("Rate=0", "Rate=2").encode()
    assert path.with_name("TAStatsAPI.ini.bak").read_bytes() == INI.encode()
    assert "already on" in game_setup.enable(path, 5)
    path.write_text("[x]\n")
    with pytest.raises(ValueError):
        game_setup.enable(path)


def test_finds_no_keyboard_in_an_empty_system(tmp_path):
    assert CherryKeyboard.find_node(tmp_path) is None
    assert CherryKeyboard.find_node(tmp_path / "missing") is None


def test_run_is_the_default_command(monkeypatch):
    seen = []

    async def fake_run(args):
        seen.append(args)
    monkeypatch.setattr(cli, "run", fake_run)
    cli.main(["--dry-run"])
    cli.main([])
    assert seen[0].dry_run and seen[1].command == "run"


class Recorder:
    def __init__(self):
        self.actions = []

    def apply(self, action):
        self.actions.append(getattr(action, "name", type(action).__name__))


def replay(player_settings):
    settings = config.load(Path("/nonexistent"))
    engine = Engine(player_settings, settings["colors"], settings["effects"])
    player = Recorder()
    pump = cli.Pump(engine, player)
    for line in (DATA / "bot_match.jsonl").read_text().splitlines():
        message = json.loads(line)
        pump.feed((message["Event"], message["Data"]))
    return player.actions


def test_recorded_match_gives_the_right_effects():
    actions = replay({"primary_id": ME})
    for name in ("my_goal", "goal", "demo", "crossbar", "crossbar_goal", "countdown", "go",
                 "final_seconds", "win", "Restore"):
        assert name in actions, name
    assert actions.count("final_seconds") == 10 and actions.count("win") == 1


def test_unknown_player_is_asked_for_once(caplog):
    with caplog.at_level(logging.WARNING):
        actions = replay({})
    asks = [r.message for r in caplog.records if "which player" in r.message]
    assert len(asks) == 2  # two matches in the recording
    assert ME in asks[0] and "Unknown" not in asks[0]
    assert "my_goal" not in actions and "goal" in actions
