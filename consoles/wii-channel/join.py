"""join.py start.bin launcher.dol channel.dol: adds to the launcher the code that the Wii runs first, at 0x3400."""
import struct
import sys

start, dol = open(sys.argv[1], "rb").read(), open(sys.argv[2], "rb").read()
start += bytes(-len(start) % 32)
header = list(struct.unpack(">57I", dol[:228]))
free = header.index(0, 36, 43) - 36  # the first of the 7 code sections without a size
header[free], header[18 + free], header[36 + free], header[56] = len(dol), 0x80003400, len(start), 0x80003400
open(sys.argv[3], "wb").write(struct.pack(">57I", *header) + dol[228:] + start)
