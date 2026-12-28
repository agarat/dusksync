"""pack.py channel.dol CERTS COMMON_KEY sound.wav logo.png icon.png output.wad

Makes the channel: its banner and icon in the format of the Wii Menu, and the .wad. COMMON_KEY is a file with the 16
bytes of the Wii's common key, and CERTS is its /sys/cert.sys. Neither is part of this project."""
import hashlib
import struct
import sys

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from PIL import Image

TITLE = bytes.fromhex("0001000144534b53")  # DSKS, as in ../wii/source/channel.h
VERSION, IOS, NAME = 1, 58, "Dusksync"
BACK = (0x10, 0x1C, 0x22)  # NIGHT in art/draw.py
pad = lambda data, size: data + bytes(-len(data) % size)


def archive(files):
    """U8: a tree of folders and files."""
    nodes, names, blobs = [[1, 0, 0, 0]], b"\0", []

    def add(tree, parent):
        nonlocal names
        for name, value in tree.items():
            index = len(nodes)
            nodes.append([isinstance(value, dict), len(names), parent, 0])
            names += name.encode() + b"\0"
            if isinstance(value, dict):
                add(value, index)
                nodes[index][3] = len(nodes)
            else:
                blobs.append((index, value))
    add(files, 0)
    nodes[0][3] = len(nodes)
    size = 12 * len(nodes) + len(names)
    data, start = b"", (0x20 + size + 31) // 32 * 32
    for index, blob in blobs:
        nodes[index][2:] = start + len(data), len(blob)
        data += pad(blob, 32)
    table = b"".join(struct.pack(">III", folder << 24 | name, a, b) for folder, name, a, b in nodes) + names
    return pad(struct.pack(">IIII16x", 0x55AA382D, 0x20, size, start) + table, 32) + data


def compress(data):
    """LZ77 as the Wii Menu reads it."""
    out, seen, at = bytearray(b"LZ77\x10" + len(data).to_bytes(3, "little")), {}, 0
    while at < len(data):
        flags = len(out)
        out.append(0)
        for bit in range(8):
            if at >= len(data):
                break
            before, best, length = seen.get(data[at:at + 3], ()), 0, 0
            for old in before[-16:]:
                if at - old > 4096:
                    continue
                n = 3
                while n < 18 and at + n < len(data) and data[old + n] == data[at + n]:
                    n += 1
                if n > length:
                    best, length = old, n
            if length >= 3 and at + 3 <= len(data):
                out[flags] |= 0x80 >> bit
                out += struct.pack(">H", (length - 3) << 12 | (at - best - 1))
            else:
                length = 1
                out.append(data[at])
            for i in range(at, at + length):
                seen.setdefault(data[i:i + 3], []).append(i)
            at += length
    return bytes(out)


def signed(data):
    return struct.pack(">4sI8x", b"IMD5", len(data)) + hashlib.md5(data).digest() + data


def texture(image):
    """TPL in RGB565, in blocks of 4 by 4."""
    width, height = image.size
    pixels = image.convert("RGB").load()
    data = b"".join(struct.pack(">H", (r >> 3) << 11 | (g >> 2) << 5 | b >> 3)
                    for by in range(0, height, 4) for bx in range(0, width, 4)
                    for y in range(by, by + 4) for x in range(bx, bx + 4) for r, g, b in [pixels[x, y]])
    head = struct.pack(">IIIII", 0x0020AF30, 1, 0xC, 0x14, 0) + struct.pack(">HHIIIIIIfBBBB", height, width, 4, 0x40, 0, 0, 1, 1, 0, 0, 0, 0, 0)
    return head.ljust(0x40, b"\0") + data


def section(name, data):
    data = pad(data, 4)
    return name + struct.pack(">I", 8 + len(data)) + data


def layout(width, height, pictures):
    """BRLYT. pictures: (name, x, y, width, height), each one with the texture of its name."""
    def pane(name, x, y, w, h):
        return struct.pack(">BBBB16s8x3f3f2f2f", 1, 4, 255, 0, name.encode(), x, y, 0, 0, 0, 0, 1, 1, w, h)
    names, offsets = b"", b""
    for name, *_ in pictures:
        offsets += struct.pack(">II", 8 * len(pictures) + len(names), 0)
        names += name.encode() + b".tpl\0"
    materials = [struct.pack(">20s12h16sIHBB5fIBBBB", name.encode(), *[0] * 4, *[255] * 8, b"\xff" * 16, 0x00800111, i, 0, 0,
                             0, 0, 0, 1, 1, 0x01041E00, 0x77, 0, 0, 0) for i, (name, *_) in enumerate(pictures)]
    first = 12 + 4 * len(pictures)
    sections = [
        section(b"lyt1", struct.pack(">B3xff", 1, width, height)),
        section(b"txl1", struct.pack(">HH", len(pictures), 0) + offsets + names),
        section(b"mat1", struct.pack(">HH", len(pictures), 0) + b"".join(struct.pack(">I", first + sum(map(len, materials[:i]))) for i in range(len(materials))) + b"".join(materials)),
        section(b"pan1", pane("RootPane", 0, 0, width, height)), section(b"pas1", b""),
        *(section(b"pic1", pane(*picture) + b"\xff" * 16 + struct.pack(">HBB8f", i, 1, 0, 0, 0, 1, 0, 0, 1, 1, 1)) for i, picture in enumerate(pictures)),
        section(b"pae1", b""), section(b"grp1", struct.pack(">16sHH", b"RootGroup", 0, 0))]
    body = b"".join(sections)
    return struct.pack(">4sIIHH", b"RLYT", 0xFEFF0008, 16 + len(body), 16, len(sections)) + body


def animation(name, frames, loops, tracks):
    """BRLAN. tracks: {what moves: [(frame, value, slope), ...]}; 1 is the height, 6 and 7 are the scale."""
    curves, offsets = b"", b""
    for target, keys in tracks.items():
        offsets += struct.pack(">I", 8 + 4 * len(tracks) + len(curves))
        curves += struct.pack(">BBHHHI", 0, target, 0x200, len(keys), 0, 12) + b"".join(struct.pack(">3f", *key) for key in keys)
    moves = b"RLPA" + struct.pack(">B3x", len(tracks)) + offsets + curves
    entry = struct.pack(">20sB3xI", name.encode(), 1, 0x1C) + moves
    body = section(b"pai1", struct.pack(">HBxHHII", frames, loops, 0, 1, 0x14, 0x18) + entry)
    return struct.pack(">4sIIHH", b"RLAN", 0xFEFF0008, 16 + len(body), 16, 1) + body


def scene(kind, width, height, logo):
    back = Image.new("RGB", (8, 8), BACK)
    middle = 0 if kind == "icon" else 52  # the buttons cover the lower part of the banner
    still = {1: [(0, middle, 0), (120, middle + 4, 0), (240, middle, 0)]}
    grow = [(0, .8, 0), (45, 1, 0)]
    animations = {"icon.brlan": animation("logo", 240, 1, still)} if kind == "icon" else {
        "banner_Start.brlan": animation("logo", 45, 0, {6: grow, 7: grow}), "banner_Loop.brlan": animation("logo", 240, 1, still)}
    return archive({"arc": {"anim": animations,
                            "blyt": {f"{kind}.brlyt": layout(width, height, [("back", 0, 0, width, height), ("logo", 0, middle, *logo.size)])},
                            "timg": {"back.tpl": texture(back), "logo.tpl": texture(logo)}}})


def forge(data, start, at):
    """Changes an unused number until the hash starts with 0: patched versions of IOS accept it without a signature."""
    data = bytearray(data)
    for number in range(65536):
        struct.pack_into(">H", data, at, number)
        if hashlib.sha1(data[start:]).digest()[0] == 0:
            return bytes(data)
    raise SystemExit("no hash starts with 0")


def main(dol, certs, common, wav, logo, icon, output):
    dol, certs, common, wav = (open(path, "rb").read() for path in (dol, certs, common, wav))
    icon_arc, banner_arc = scene("icon", 170, 96, Image.open(icon)), scene("banner", 608, 456, Image.open(logo))
    meta = archive({"meta": {"banner.bin": signed(compress(banner_arc)), "icon.bin": signed(compress(icon_arc)), "sound.bin": signed(wav)}})
    imet = bytes(0x40) + struct.pack(">4sIIIIII", b"IMET", 0x600, 3, len(icon_arc), len(banner_arc), len(wav), 1)
    name = NAME.encode("utf-16-be").ljust(84, b"\0")
    imet += name * 8 + bytes(84) + name  # one for each language; the ninth is not used
    imet = imet.ljust(0x600, b"\0")
    contents = [bytes(0x40) + imet[:-16] + hashlib.md5(imet).digest() + meta, dol]

    key = hashlib.md5(b"Dusksync channel").digest()
    locked = Cipher(algorithms.AES(common), modes.CBC(TITLE + bytes(8))).encryptor().update(key)
    ticket = bytearray(0x2A4)
    struct.pack_into(">I", ticket, 0, 0x10001)
    ticket[0x140:0x15A] = b"Root-CA00000001-XS00000003"
    ticket[0x1BF:0x1CF], ticket[0x1D0:0x1D8], ticket[0x1DC:0x1E4], ticket[0x1E4:0x1E6] = locked, bytes(4) + b"DSKS", TITLE, b"\xff\xff"
    ticket[0x222:0x242] = b"\xff" * 32
    tmd = bytearray(0x1E4)
    struct.pack_into(">I", tmd, 0, 0x10001)
    tmd[0x140:0x15A] = b"Root-CA00000001-CP00000004"
    # any region (3) and full access to the hardware (3), which Nintendont needs
    struct.pack_into(">QQIHHH", tmd, 0x184, 0x0000000100000000 | IOS, int.from_bytes(TITLE), 1, 0, 0, 3)
    struct.pack_into(">IHHH", tmd, 0x1D8, 3, VERSION, len(contents), 1)
    data = b""
    for i, content in enumerate(contents):
        tmd += struct.pack(">IHHQ20s", i, i, 1, len(content), hashlib.sha1(content).digest())
        data += pad(Cipher(algorithms.AES(key), modes.CBC(struct.pack(">H14x", i))).encryptor().update(pad(content, 16)), 64)
    ticket, tmd = forge(ticket, 0x140, 0x24E), forge(tmd, 0x140, 0x1E2)
    head = struct.pack(">I2sHIIIIII", 0x20, b"Is", 0, len(certs), 0, len(ticket), len(tmd), len(data), 0)
    open(output, "wb").write(b"".join(pad(part, 64) for part in (head, certs, ticket, tmd, data)))


if __name__ == "__main__":
    main(*sys.argv[1:])
