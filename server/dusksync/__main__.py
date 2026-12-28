"""Command line: dusksync init, add, remove, serve, import."""
import argparse
import logging
import os
import signal
import sys
import threading
from pathlib import Path

from . import __version__, app
from .config import CONSOLES, LANGUAGES, TEMPLATE, ConfigError, Keys, check_server, load
from .save import GAMES
from .store import Store


def _local_timezone():
    _, found, name = os.path.realpath("/etc/localtime").partition("zoneinfo/")
    return name if found else "UTC"


def init(args):
    if args.config.exists():
        raise ConfigError(f"{args.config} already exists")
    args.config.parent.mkdir(parents=True, exist_ok=True)
    args.config.write_text(TEMPLATE.format(region=args.region, timezone=args.timezone, language=args.language))
    try:
        key = Keys(load(args.config).data).create()
    except ConfigError:
        args.config.unlink()
        raise
    print(f"Created {args.config}\n\nWeb page user: admin\nWeb page key:  {key}\n\n"
          "Write the key down: it is not shown again.")


def add(args):
    config = load(args.config)
    check_server(args.server)
    target = args.out / CONSOLES[args.type] / "config.ini"
    if target.exists():
        raise ConfigError(f"{target} already exists")
    key = Keys(config.data).add(args.name, args.type)
    target.parent.mkdir(parents=True, exist_ok=True)
    with open(os.open(target, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as file:
        file.write(f"; Dusksync, {args.name}\nserver = {args.server}\nkey = {key}\nregion = {config.region}\n"
                   "language = auto   ; en, es, or auto: the one of the Wii or 3DS, and English on the Switch\n")
    print(f"Copy the contents of {args.out} to the root of the SD card.\nKeep config.ini private: it holds this console's key.")


def remove(args):
    Keys(load(args.config).data).remove(args.name)
    print(f"{args.name} can no longer sync. Its saves stay in the history.")


def import_early(args):
    try:
        count = Store(load(args.config)).import_early(args.folder / "partidas.db")
    except Exception as error:
        raise ConfigError(f"nothing was imported: {error}") from error
    print(f"Imported {count} versions.")


def serve(args):
    config = load(args.config)
    server = app.make_server(config)
    server.keys.names()  # fails early if keys.json is missing
    stop = threading.Event()
    threading.Thread(target=server.store.keep_backups, args=(stop,), daemon=True).start()

    def leave(*_):
        stop.set()
        threading.Thread(target=server.shutdown).start()

    signal.signal(signal.SIGTERM, leave)
    signal.signal(signal.SIGINT, leave)
    logging.info("Dusksync %s on port %d", __version__, config.port)
    server.serve_forever()
    server.server_close()


def main(argv=None):
    parser = argparse.ArgumentParser(prog="dusksync", description="One Twilight Princess save across your consoles.")
    parser.add_argument("--version", action="version", version=__version__)
    parser.add_argument("--config", type=Path, default=Path("config.toml"), help="default: config.toml")
    commands = parser.add_subparsers(dest="command", required=True)

    def command(name, action, text):
        sub = commands.add_parser(name, help=text, description=text)
        sub.set_defaults(action=action)
        return sub

    sub = command("init", init, "Create config.toml and the key of the web page.")
    sub.add_argument("--region", choices=GAMES, default="USA")
    sub.add_argument("--timezone", default=_local_timezone(), help="the one your consoles use, such as America/Santiago")
    sub.add_argument("--language", choices=LANGUAGES, default="en")
    sub = command("add", add, "Give a console its key and write its config.ini.")
    sub.add_argument("name", help="any name you will recognize")
    sub.add_argument("--type", choices=CONSOLES, required=True)
    sub.add_argument("--server", required=True, help="https://name, or http://192.168.x.x:port inside your home network")
    sub.add_argument("--out", type=Path, required=True, help="folder to fill with what goes on the SD card")
    sub = command("remove", remove, "Cancel the key of a console.")
    sub.add_argument("name")
    command("serve", serve, "Start the server.")
    sub = command("import", import_early, "Bring the database of the version from before Dusksync had a name.")
    sub.add_argument("folder", type=Path)

    args = parser.parse_args(argv)
    logging.basicConfig(level=logging.INFO, format="%(message)s")
    try:
        args.action(args)
    except (ConfigError, OSError) as error:
        print(f"dusksync: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
