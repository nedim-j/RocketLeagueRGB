"""Settings: built-in defaults, overridden by the user's file."""
from __future__ import annotations

import os
import re
import tomllib
from importlib import resources
from pathlib import Path
from typing import Any

HEX = re.compile(r"[0-9A-Fa-f]{6}")


def user_config_path() -> Path:
    base = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")
    return base / "rocketleague-rgb" / "config.toml"


def defaults_text() -> str:
    return resources.files(__package__).joinpath("default_config.toml").read_text()


def merge(base: dict, override: dict, where: str = "") -> dict:
    result = dict(base)
    for key, value in override.items():
        name = f"{where}{key}"
        if key not in base:
            raise ValueError(f"unknown setting: {name}")
        if isinstance(base[key], dict):
            if not isinstance(value, dict):
                raise ValueError(f"{name} must be a section")
            result[key] = merge(base[key], value, name + ".")
        elif type(value) is not type(base[key]):
            raise ValueError(f"{name} must be a {type(base[key]).__name__}")
        else:
            result[key] = value
    return result


def load(path: Path | None = None) -> dict[str, Any]:
    """path: None means the user's file, if there is one."""
    config = tomllib.loads(defaults_text())
    path = path or user_config_path()
    if path.exists():
        try:
            config = merge(config, tomllib.loads(path.read_text()))
        except (ValueError, tomllib.TOMLDecodeError) as e:
            raise SystemExit(f"{path}: {e}") from None
    colors = [*config["colors"].items(), ("keyboard.fallback_color",
                                          config["keyboard"]["fallback_color"])]
    for name, value in colors:
        if not HEX.fullmatch(value):
            raise SystemExit(f"{path}: {name} must be 6 hex digits, like FF5000")
    config["colors"] = {k: v.upper() for k, v in config["colors"].items()}
    return config
