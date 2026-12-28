"""Reads and writes the Twilight Princess save inside a GameCube memory card image (.raw).

Layout as in Dolphin, Source/Core/Core/HW/GCMemcard. Nintendont's cards count time with the Wii clock and a .gci with
the GameCube clock, which is the one the ports read.
"""
import struct

from .save import BLOCK, ENTRY, PLAYED, SAVED, SaveError, convert

FIRST = 5  # first data block: header, two directories and two block maps come before
ENTRIES = 127
END = 0xFFFF


def _checksums(data):
    words = struct.unpack(f">{len(data) // 2}H", data)
    total = sum(words) & 0xFFFF
    inverse = sum(w ^ 0xFFFF for w in words) & 0xFFFF
    return struct.pack(">HH", 0 if total == 0xFFFF else total, 0 if inverse == 0xFFFF else inverse)


def _newest(copies, counter_at):
    """Index of the newest valid copy. copies: (stored checksum, covered data)."""
    valid = [(struct.unpack_from(">h", body, counter_at)[0], -i)
             for i, (stored, body) in enumerate(copies) if stored == _checksums(body)]
    if not valid:
        raise SaveError("card_damaged")
    return -max(valid)[1]


class _Card:
    def __init__(self, content):
        if len(content) < FIRST * BLOCK or content[0x1FC:0x200] != _checksums(content[:0x1FC]):
            raise SaveError("card_damaged")
        if len(content) != struct.unpack_from(">H", content, 0x22)[0] * 0x20000:
            raise SaveError("card_damaged")
        self.content = content
        directories = [content[i * BLOCK:(i + 1) * BLOCK] for i in (1, 2)]
        maps = [content[i * BLOCK:(i + 1) * BLOCK] for i in (3, 4)]
        self.directory_index = _newest([(d[0x1FFC:], d[:0x1FFC]) for d in directories], 0x1FFA)
        self.map_index = _newest([(m[:4], m[4:]) for m in maps], 0)
        self.directory = directories[self.directory_index]
        self.map = maps[self.map_index]
        self.next = struct.unpack_from(">4091H", self.map, 0xA)

    def find(self, game):
        for offset in range(0, ENTRIES * ENTRY, ENTRY):
            if self.directory[offset:offset + len(game)] == game:
                return offset, self.directory[offset:offset + ENTRY]
        return None, None

    def blocks(self, entry):
        block, count = struct.unpack_from(">HH", entry, 0x36)
        chain = []
        while block != END and len(chain) < count:
            if not FIRST <= block < len(self.content) // BLOCK:
                raise SaveError("card_damaged")
            chain.append(block)
            block = self.next[block - FIRST]
        if block != END or not chain or len(chain) != count:
            raise SaveError("card_damaged")
        return chain

    def allocate(self, count):
        """Free blocks for a new save and the block map that includes them."""
        free = [b for b in range(FIRST, min(len(self.content) // BLOCK, FIRST + len(self.next)))
                if self.next[b - FIRST] == 0]
        if len(free) < count:
            raise SaveError("card_full")
        chain, body = free[:count], bytearray(self.map[4:])
        for block, following in zip(chain, chain[1:] + [END]):
            struct.pack_into(">H", body, 6 + 2 * (block - FIRST), following)
        struct.pack_into(">hHH", body, 0, _next_counter(body, 0), len(free) - count, chain[-1])
        return chain, _checksums(body) + body


def _next_counter(body, at):
    return (struct.unpack_from(">h", body, at)[0] + 1 + 0x8000) % 0x10000 - 0x8000


def extract(content, game):
    """The save as a canonical .gci, or None if the card does not have it."""
    card = _Card(content)
    _, entry = card.find(game)
    if entry is None:
        return None
    data = b"".join(content[b * BLOCK:(b + 1) * BLOCK] for b in card.blocks(entry))
    return entry + convert(data, lambda ticks: (ticks * 2 + 1) // 3, (SAVED, PLAYED))  # exact inverse of insert


def insert(content, gci):
    """A new card image with the save replaced, or added if it was missing."""
    card = _Card(content)
    new, data = gci[:ENTRY], convert(gci[ENTRY:], lambda ticks: ticks * 3 // 2, (SAVED, PLAYED))
    count = struct.unpack_from(">H", new, 0x38)[0]
    offset, old = card.find(new[:6])
    if len(data) != count * BLOCK or (old and new[0x38:0x3A] != old[0x38:0x3A]):
        raise SaveError("save_damaged")

    result = bytearray(content)
    if old:
        chain, position = card.blocks(old), old[0x36:0x38]
    else:
        offset, _ = card.find(b"\xff" * ENTRY)
        if offset is None:
            raise SaveError("card_full")
        chain, block_map = card.allocate(count)
        position = struct.pack(">H", chain[0])
        target = (4 - card.map_index) * BLOCK
        result[target:target + BLOCK] = block_map
    for i, block in enumerate(chain):
        result[block * BLOCK:(block + 1) * BLOCK] = data[i * BLOCK:(i + 1) * BLOCK]
    # Like the console: the older directory copy is rewritten and becomes the active one.
    body = bytearray(card.directory[:0x1FFC])
    body[offset:offset + ENTRY] = new[:0x36] + position + new[0x38:]
    struct.pack_into(">h", body, 0x1FFA, _next_counter(body, 0x1FFA))
    target = (2 - card.directory_index) * BLOCK
    result[target:target + BLOCK] = body + _checksums(body)
    return bytes(result)
