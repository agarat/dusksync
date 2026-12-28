"""Twilight Princess saves (.gci): validation, contents and clocks.

The canonical save keeps GameCube ticks and local time, like the original game.
"""
import dataclasses
import struct
from datetime import datetime, timedelta, timezone

BLOCK = 0x2000
ENTRY = 0x40  # directory entry that opens a .gci
SIZE = ENTRY + 4 * BLOCK
SLOT = 0xA94  # SAVEDATA_SIZE in zeldaret/tp
CLOCK = 40_500_000  # GameCube ticks per second
SAVED, PLAYED = 0x28, 0x1A8  # mDateIpl and mTotalTime
GAMES = {"USA": b"GZ2E01", "EUR": b"GZ2P01"}
FILE_NAME = b"gczelda2"


class SaveError(ValueError):
    """`code` travels to the console, which translates it."""

    def __init__(self, code):
        super().__init__(code)
        self.code = code


@dataclasses.dataclass(frozen=True)
class Slot:
    number: int
    name: str
    hearts: float
    rupees: int
    played: int  # seconds
    saved: datetime | None  # local time, without zone


def _used(data, start):
    """Whether the slot has a valid checksum and a player name."""
    total = sum(data[start:start + SLOT - 8])
    stored = struct.unpack_from(">II", data, start + SLOT - 8)
    return stored == (total, -(total + SLOT - 8) % 2**32) and data[start + 0x1B4] != 0


def _slots(data):
    for number in range(3):
        for sector in (0x4000, 0x6000):  # the save and its copy
            start = sector + 8 + number * SLOT
            if _used(data, start):
                yield number + 1, start
                break


def check(gci, region):
    if len(gci) != SIZE or gci[8:0x28].rstrip(b"\0") != FILE_NAME or gci[:6] not in GAMES.values():
        raise SaveError("not_a_save")
    if gci[:6] != GAMES[region]:
        raise SaveError("wrong_region")
    if not any(_slots(gci[ENTRY:])):
        raise SaveError("empty_save")


def describe(gci):
    data, found = gci[ENTRY:], []
    for number, start in _slots(data):
        _, life, rupees = struct.unpack_from(">3H", data, start)
        date, played = (struct.unpack_from(">Q", data, start + field)[0] // CLOCK for field in (SAVED, PLAYED))
        try:
            saved = datetime(2000, 1, 1) + timedelta(seconds=date)
        except OverflowError:
            saved = None
        name = data[start + 0x1B4:start + 0x1C5].split(b"\0")[0].decode("latin-1")
        found.append(Slot(number, name, life / 4, rupees, played, saved))
    return found


def summary(gci, console):
    """What the apps show: quarters of a heart, rupees and the console it came from, of the slot saved last."""
    last = max(describe(gci), key=lambda slot: slot.saved or datetime.min)
    name = "".join(char for char in console if char.isprintable())
    return f"{round(last.hearts * 4)} {last.rupees} {name}"


def convert(data, change, fields):
    """Applies `change` to 64-bit tick fields of every used slot and rewrites the checksums.

    Same fields as GCtoWiiTimeConvert (d_file_select.cpp) and m_Do_MemCardRWmng.cpp in zeldaret/tp.
    """
    if len(data) != 4 * BLOCK:
        return data
    data = bytearray(data)
    for sector in (0x4000, 0x6000):
        converted = False
        for start in range(sector + 8, sector + 8 + 3 * SLOT, SLOT):
            if not _used(data, start):
                continue
            for field in fields:
                ticks = change(struct.unpack_from(">Q", data, start + field)[0])
                struct.pack_into(">Q", data, start + field, min(max(ticks, 0), 2**64 - 1))
            total = sum(data[start:start + SLOT - 8])
            struct.pack_into(">II", data, start + SLOT - 8, total, -(total + SLOT - 8) % 2**32)
            converted = True
        if converted:
            words = struct.unpack_from(">4094H", data, sector)
            struct.pack_into(">HH", data, sector + 0x1FFC, sum(words) & 0xFFFF, sum(w ^ 0xFFFF for w in words) & 0xFFFF)
    return bytes(data)


def _shift(ticks, zone, sign, source):
    """Moves ticks by the offset the zone had at that moment."""
    try:
        moment = datetime(2000, 1, 1, tzinfo=source) + timedelta(seconds=ticks // CLOCK)
        offset = (moment.astimezone(zone) if source else moment.replace(tzinfo=zone)).utcoffset()
    except OverflowError:
        return ticks
    return ticks + sign * int(offset.total_seconds()) * CLOCK


def from_port(gci, zone):
    """Turns a port's save into the one the original game would write.

    The ports store the checksum of each copy with its bytes reversed. Dusklight also stores dates in UTC: pass the
    consoles' time zone for it, or None for a port that keeps local time.
    """
    change = (lambda ticks: _shift(ticks, zone, 1, timezone.utc)) if zone else (lambda ticks: ticks)
    return gci[:ENTRY] + convert(gci[ENTRY:], change, (SAVED,))


def to_utc_port(gci, zone):
    return gci[:ENTRY] + convert(gci[ENTRY:], lambda ticks: _shift(ticks, zone, -1, None), (SAVED,))
