"""Finds Rocket League's Stats API settings file and switches the API on."""
from __future__ import annotations

import re
import shutil
from pathlib import Path

APP_ID = "252950"
PREFIX_FILE = ("steamapps/compatdata/" + APP_ID + "/pfx/drive_c/users/steamuser/Documents/"
               "My Games/Rocket League/TAGame/Config/TAStatsAPI.ini")
INSTALL_FILE = "steamapps/common/rocketleague/TAGame/Config/DefaultStatsAPI.ini"
STEAM_ROOTS = (".local/share/Steam", ".steam/steam",
               ".var/app/com.valvesoftware.Steam/.local/share/Steam")
RATE = re.compile(r"^(PacketSendRate\s*=\s*)([0-9.]+)", re.MULTILINE)


def steam_libraries(home: Path) -> list[Path]:
    libraries: list[Path] = []
    for root in STEAM_ROOTS:
        vdf = home / root / "steamapps/libraryfolders.vdf"
        if vdf.exists():
            for match in re.finditer(r'"path"\s+"([^"]+)"', vdf.read_text(errors="replace")):
                libraries.append(Path(match.group(1).replace("\\\\", "\\")))
        libraries.append(home / root)
    unique: list[Path] = []
    for library in libraries:
        if library.exists() and library.resolve() not in {u.resolve() for u in unique}:
            unique.append(library)
    return unique


def find_settings(home: Path | None = None) -> Path | None:
    """The file the game reads: the user's copy if it exists, else the default."""
    home = home or Path.home()
    for library in steam_libraries(home):
        for name in (PREFIX_FILE, INSTALL_FILE):
            if (library / name).exists():
                return library / name
    return None


def game_running() -> bool:
    for cmdline in Path("/proc").glob("[0-9]*/cmdline"):
        try:
            if b"RocketLeague.exe" in cmdline.read_bytes():
                return True
        except OSError:
            continue
    return False


def enable(path: Path, rate: int = 2) -> str:
    """Sets PacketSendRate; keeps the original as .bak. Returns what happened."""
    raw = path.read_bytes().decode("utf-8", errors="surrogateescape")
    match = RATE.search(raw)
    if match is None:
        raise ValueError(f"no PacketSendRate in {path}")
    if float(match.group(2)) > 0:
        return f"already on (PacketSendRate={match.group(2)}): {path}"
    backup = path.with_name(path.name + ".bak")
    if not backup.exists():
        shutil.copy2(path, backup)
    path.write_bytes(RATE.sub(rf"\g<1>{rate}", raw, count=1).encode("utf-8", "surrogateescape"))
    return f"switched on (PacketSendRate={rate}), original saved as {backup.name}: {path}"
