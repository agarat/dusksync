"""config.toml and keys.json."""
import dataclasses
import hashlib
import hmac
import ipaddress
import json
import os
import secrets
import tomllib
import urllib.parse
from pathlib import Path
from zoneinfo import ZoneInfo

from .save import GAMES

LANGUAGES = ("en", "es")
# Where each console keeps its config.ini, from the root of its SD card.
CONSOLES = {
    "wii": "apps/dusksync",
    "3ds": "3ds/dusksync",
    "switch": "switch/dusklight/mod_data/io.github.agarat.dusksync",
}
TEMPLATE = """\
# Dusksync server. Restart it after changing this file.
port = 8090
region = "{region}"          # USA or EUR: the region of your disc, the same on every console
timezone = "{timezone}"      # the one your consoles use
language = "{language}"        # language of the web page: en or es
data = "data"           # saves and keys; relative to this file

[backup]
folder = "data/backups" # better on another disk
keep_days = 30

[history]
keep = 500              # versions; the current one and those waiting for a choice always stay
"""


class ConfigError(Exception):
    pass


@dataclasses.dataclass(frozen=True)
class Config:
    port: int
    region: str
    timezone: ZoneInfo
    language: str
    data: Path
    backup_folder: Path
    backup_days: int
    history: int


def load(path):
    path = Path(path)
    try:
        raw = tomllib.loads(path.read_text(encoding="utf-8-sig"))
    except FileNotFoundError:
        raise ConfigError(f"{path} does not exist. Create it with: dusksync init") from None
    except (OSError, UnicodeDecodeError, tomllib.TOMLDecodeError) as error:
        raise ConfigError(f"{path}: {error}") from None

    def take(table, name, default, valid, hint, prefix=""):
        value = table.pop(name, default)
        if type(value) is not type(default) or not valid(value):
            raise ConfigError(f"{path}: {prefix}{name} = {value!r} is not valid; it must be {hint}")
        return value

    def section(name):
        return take(raw, name, {}, lambda _: True, f"a section, [{name}]")

    backup, history = section("backup"), section("history")
    zone = take(raw, "timezone", "UTC", bool, "a name such as America/Santiago")
    try:
        zone = ZoneInfo(zone)
    except (KeyError, ValueError, OSError):  # ZoneInfoNotFoundError is a KeyError
        raise ConfigError(f"{path}: timezone = {zone!r} is unknown") from None
    root = path.resolve().parent
    config = Config(
        port=take(raw, "port", 8090, lambda v: 0 < v < 65536, "a number from 1 to 65535"),
        region=take(raw, "region", "USA", GAMES.__contains__, "USA or EUR"),
        timezone=zone,
        language=take(raw, "language", "en", LANGUAGES.__contains__, "en or es"),
        data=root / take(raw, "data", "data", bool, "a folder"),
        backup_folder=root / take(backup, "folder", "data/backups", bool, "a folder", "backup."),
        backup_days=take(backup, "keep_days", 30, lambda v: v > 0, "a number of days", "backup."),
        history=take(history, "keep", 500, lambda v: v > 0, "a number of versions", "history."),
    )
    for table, prefix in ((raw, ""), (backup, "backup."), (history, "history.")):
        for name in table:
            raise ConfigError(f"{path}: {prefix}{name} is not a known setting")
    return config


def check_server(address):
    """The same rule the consoles apply: plain HTTP would expose the key outside a home network."""
    problem = f"{address!r} is not valid. Use https://name, or http://192.168.x.x:port inside your home network"
    try:
        url = urllib.parse.urlsplit(address)
        port_ok = url.port is None or url.port > 0
    except ValueError:
        raise ConfigError(problem) from None
    if not url.hostname or not port_ok or url.path or url.query or url.fragment or url.username or len(address) > 120:
        raise ConfigError(problem)
    if url.scheme == "http":
        try:
            ip = ipaddress.IPv4Address(url.hostname)
        except ValueError:
            raise ConfigError(problem) from None
        if not any(ip in ipaddress.IPv4Network(n) for n in
                   ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16", "127.0.0.0/8")):
            raise ConfigError(problem)
    elif url.scheme != "https":
        raise ConfigError(problem)


def _digest(key):
    return hashlib.sha256(key).hexdigest()


class Keys:
    """keys.json holds only hashes. It is read on every request, so changes need no restart."""

    def __init__(self, folder):
        self.path = Path(folder) / "keys.json"

    def _read(self):
        try:
            return json.loads(self.path.read_text())
        except FileNotFoundError:
            raise ConfigError(f"{self.path} does not exist. Create it with: dusksync init") from None

    def _write(self, content):
        self.path.parent.mkdir(parents=True, exist_ok=True)
        temporary = self.path.with_suffix(".new")
        with open(os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as file:
            json.dump(content, file, indent=2)
        temporary.replace(self.path)

    def create(self):
        """Starts a new file and returns the key of the web page."""
        if self.path.exists():
            raise ConfigError(f"{self.path} already exists")
        key = secrets.token_urlsafe(32)
        self._write({"admin": _digest(key.encode()), "consoles": {}})
        return key

    def add(self, name, kind):
        content = self._read()
        if name in content["consoles"]:
            raise ConfigError(f"there is already a console named {name!r}")
        key = secrets.token_urlsafe(32)
        content["consoles"][name] = {"type": kind, "key": _digest(key.encode())}
        self._write(content)
        return key

    def remove(self, name):
        content = self._read()
        if content["consoles"].pop(name, None) is None:
            raise ConfigError(f"there is no console named {name!r}")
        self._write(content)

    def console(self, key):
        """(name, type) of the owner of a key, or None."""
        digest = _digest(key)
        for name, console in self._read()["consoles"].items():
            if hmac.compare_digest(console["key"], digest):
                return name, console["type"]
        return None

    def names(self):
        return list(self._read()["consoles"])

    def is_admin(self, key):
        return hmac.compare_digest(self._read()["admin"], _digest(key))
