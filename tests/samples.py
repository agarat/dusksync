"""Generated memory cards and saves. Never add a real one here."""
import struct
from datetime import datetime

BLOCK = 0x2000
TICKS = 40_500_000


def sums(data):
    words = struct.unpack(f">{len(data) // 2}H", data)
    total, inverse = sum(words) & 0xFFFF, sum(w ^ 0xFFFF for w in words) & 0xFFFF
    return struct.pack(">HH", total % 0xFFFF, inverse % 0xFFFF)


def entry(game=b"GZ2E", first=5, count=3, mtime=100, name=b"gczelda2"):
    return (game + b"01\xff\x02" + name.ljust(32, b"\0") + struct.pack(">I", mtime)
            + bytes(10) + struct.pack(">HH", first, count) + b"\xff\xff" + bytes(4))


def directory(counter, *entries):
    body = b"".join(entries).ljust(0x1FFA, b"\xff") + struct.pack(">h", counter)
    return body + sums(body)


def bat(counter, chain, free=None, last=9):
    body = struct.pack(">hHH", counter, 59 - len(chain) if free is None else free, last)
    body += b"".join(struct.pack(">H", chain.get(b, 0)) for b in range(5, 5 + 0xFFB))
    return sums(body) + body


def header():
    data = bytearray(b"\xff" * BLOCK)
    data[:0x26] = bytes(0x22) + struct.pack(">HH", 4, 0)
    data[0x1FC:0x200] = sums(bytes(data[:0x1FC]))
    return bytes(data)


OTHER = entry(b"GALE", 7, 1, name=b"melee")


def make_card():
    """A 4 Mbit card: Zelda in blocks 5, 8 and 6; another game in 7."""
    chain = {5: 8, 8: 6, 6: 0xFFFF, 7: 0xFFFF}
    # Copy 0 is old: it points elsewhere, to catch anyone using it.
    system = (header() + directory(1, entry(first=7, count=1)) + directory(2, entry(), OTHER)
              + bat(3, chain) + bat(2, {5: 0xFFFF}))
    return system + b"".join(bytes([b]) * BLOCK for b in range(5, 64))


def card_without_save(used=(7,)):
    """The same card with only the other game; `used` are its blocks."""
    chain = {block: 0xFFFF for block in used}
    return (header() + directory(1) + directory(2, OTHER) + bat(3, chain) + bat(2, {})
            + b"".join(bytes([b]) * BLOCK for b in range(5, 64)))


def slot(date, played, name=b"Link", intact=True, rupees=0):
    body = bytearray(0xA8C)
    body[4:6] = rupees.to_bytes(2, "big")
    body[0x28:0x30] = struct.pack(">Q", date)
    body[0x1A8:0x1B0] = struct.pack(">Q", played)
    body[0x1B4:0x1B4 + len(name)] = name
    total = sum(body)
    return bytes(body) + struct.pack(">II", total, (-total - len(body)) % 2**32 if intact else 0)


def save(*slots):
    """Zelda save data: two equal copies of the three slots."""
    sector = (struct.pack(">II", 0, 6) + b"".join(slots)).ljust(0x1FFC, b"\0")
    words = struct.unpack(">4094H", sector)
    sector += struct.pack(">HH", sum(words) % 2**16, sum(w ^ 0xFFFF for w in words) % 2**16)
    return b"i" * 0x4000 + sector * 2


EMPTY = slot(0, 0, name=b"")


def gci(rupees, mtime=100, date=405_000_000, game=b"GZ2E"):
    return entry(game, first=10, count=4, mtime=mtime) + save(slot(date, 810_000_000, rupees=rupees), EMPTY, EMPTY)


def zelda_card(data, game=b"GZ2E"):
    """The usual card with Zelda in blocks 10 to 13."""
    card = make_card()
    chain = {10: 11, 11: 12, 12: 13, 13: 0xFFFF}
    return (card[:0x4000] + directory(2, entry(game, first=10, count=4)) + bat(3, chain) + bat(2, chain)
            + card[0xA000:10 * BLOCK] + data + card[14 * BLOCK:])


def ticks(*date):
    return int((datetime(*date) - datetime(2000, 1, 1)).total_seconds()) * TICKS + 7


def as_port(content):
    """The ports write the checksum of each copy with its bytes reversed."""
    content = bytearray(content)
    for sector in (0x4000, 0x6000):
        end = 0x40 + sector + BLOCK
        content[end - 4:end] = content[end - 4:end][::-1]
    return bytes(content)
