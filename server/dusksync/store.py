"""Keeps every save received and decides who uploads and who downloads."""
import dataclasses
import hashlib
import logging
import sqlite3
import threading
import time
from contextlib import closing
from datetime import date, datetime, timedelta

from .save import ENTRY

SCHEMA = """
CREATE TABLE IF NOT EXISTS versions (n INTEGER PRIMARY KEY AUTOINCREMENT, hash TEXT UNIQUE NOT NULL, gci BLOB NOT NULL,
    console TEXT NOT NULL, received INTEGER NOT NULL, pending INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS head (one INTEGER PRIMARY KEY CHECK (one = 1), hash TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS consoles (name TEXT PRIMARY KEY, seen INTEGER NOT NULL);
"""


@dataclasses.dataclass(frozen=True)
class Version:
    n: int
    hash: str
    gci: bytes
    console: str
    received: int
    pending: bool
    current: bool


def fingerprint(gci):
    """Ignores the directory entry: its date and first block change when a save is copied."""
    return hashlib.sha256(gci[ENTRY:]).hexdigest()


class Store:
    def __init__(self, config):
        self.config = config
        self.path = config.data / "dusksync.db"
        self.lock = threading.Lock()
        config.data.mkdir(parents=True, exist_ok=True)
        with closing(self._connect()) as db, db:
            db.executescript(SCHEMA)

    def _connect(self):
        db = sqlite3.connect(self.path)
        db.execute("PRAGMA synchronous = FULL")
        return db

    @staticmethod
    def _head(db):
        return db.execute("SELECT hash, gci FROM head JOIN versions USING (hash)").fetchone() or ("", None)

    def sync(self, console, gci, base):
        """Returns (action, current version, save to download). gci is None when the console has no save."""
        with self.lock, closing(self._connect()) as db, db:
            now = int(time.time())
            db.execute("REPLACE INTO consoles VALUES (?, ?)", (console, now))
            head, current = self._head(db)
            if gci is None:
                return ("download", head, current) if head else ("same", "", None)
            version = fingerprint(gci)
            if version == head:
                return "same", head, None
            known = db.execute("SELECT pending FROM versions WHERE hash = ?", (version,)).fetchone()
            if known:  # already kept here: either it waits for a choice or it was replaced
                return ("conflict", head, None) if known[0] else ("download", head, current)
            accepted = base == head
            db.execute("INSERT INTO versions (hash, gci, console, received, pending) VALUES (?, ?, ?, ?, ?)",
                       (version, gci, console, now, not accepted))
            if accepted:
                db.execute("REPLACE INTO head VALUES (1, ?)", (version,))
            db.execute("""DELETE FROM versions WHERE pending = 0 AND hash != ? AND hash NOT IN (SELECT hash FROM head)
                AND n NOT IN (SELECT n FROM versions ORDER BY n DESC LIMIT ?)""", (head, self.config.history))  # the save just replaced also stays
            return ("uploaded", version, None) if accepted else ("conflict", head, None)

    def choose(self, version, shown):
        """Makes a version current. Only conflicts up to `shown`, the newest one on the page, are settled."""
        with self.lock, closing(self._connect()) as db, db:
            if not db.execute("SELECT 1 FROM versions WHERE hash = ?", (version,)).fetchone():
                return False
            db.execute("REPLACE INTO head VALUES (1, ?)", (version,))
            db.execute("UPDATE versions SET pending = 0 WHERE n <= ? OR hash = ?", (shown, version))
            return True

    def versions(self, limit=100):
        """Newest first. The current one and those waiting for a choice are always included."""
        with closing(self._connect()) as db:
            head, _ = self._head(db)
            rows = db.execute("""SELECT n, hash, gci, console, received, pending FROM versions
                WHERE pending = 1 OR hash = ? OR n IN (SELECT n FROM versions ORDER BY n DESC LIMIT ?)
                ORDER BY n DESC""", (head, limit)).fetchall()
        return [Version(*row[:5], bool(row[5]), row[1] == head) for row in rows]

    def get(self, version):
        with closing(self._connect()) as db:
            row = db.execute("SELECT gci FROM versions WHERE hash = ?", (version,)).fetchone()
        return row and row[0]

    def source(self, version):
        """(save, console that sent it), or None."""
        with closing(self._connect()) as db:
            return db.execute("SELECT gci, console FROM versions WHERE hash = ?", (version,)).fetchone()

    def seen(self):
        with closing(self._connect()) as db:
            return dict(db.execute("SELECT name, seen FROM consoles"))

    def backup(self, today):
        """One copy a day. Copies older than keep_days are removed."""
        folder = self.config.backup_folder
        folder.mkdir(parents=True, exist_ok=True)
        target = folder / f"dusksync-{today}.db"
        if not target.exists():
            temporary = target.with_suffix(".partial")
            temporary.unlink(missing_ok=True)
            with closing(self._connect()) as db, closing(sqlite3.connect(temporary)) as copy:
                db.backup(copy)
            temporary.replace(target)
        for old in folder.glob("dusksync-????-??-??.db"):
            try:
                expired = date.fromisoformat(old.stem[9:]) <= today - timedelta(self.config.backup_days)
            except ValueError:
                continue
            if expired:
                old.unlink()

    def keep_backups(self, stop):
        while True:
            try:
                self.backup(date.today())
            except (OSError, sqlite3.Error) as error:
                logging.error("backup failed: %s", error)
            if stop.wait(3600):
                return

    def import_early(self, path):
        """Brings the database from before Dusksync had a name. Only into an empty store."""
        with closing(sqlite3.connect(f"{path.resolve().as_uri()}?mode=ro", uri=True)) as old:
            rows = old.execute("SELECT hash, gci, device, received, pending FROM versions ORDER BY n").fetchall()
            head = old.execute("SELECT hash FROM head").fetchone()
        with self.lock, closing(self._connect()) as db, db:
            if db.execute("SELECT 1 FROM versions").fetchone():
                raise ValueError("the database already has saves")
            for version, gci, console, received, pending in rows:
                if fingerprint(gci) != version:
                    raise ValueError(f"version {version[:8]} is damaged")
                moment = datetime.strptime(received, "%d/%m/%Y %H:%M").replace(tzinfo=self.config.timezone)
                db.execute("INSERT INTO versions (hash, gci, console, received, pending) VALUES (?, ?, ?, ?, ?)",
                           (version, gci, console, int(moment.timestamp()), pending))
            if head:
                db.execute("INSERT INTO head VALUES (1, ?)", head)
        return len(rows)
