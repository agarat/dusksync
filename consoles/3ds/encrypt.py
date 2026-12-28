#!/usr/bin/env python3
"""Encrypts an NCCH in place with the fixed all-zero key, which makerom does not do. Usage: encrypt.py file.cxi
The system does not read the code of an internal-memory title that is not encrypted."""
import struct
import subprocess
import sys

path = sys.argv[1]
data = bytearray(open(path, "rb").read())
assert data[0x100:0x104] == b"NCCH" and data[0x18F] & 4, "expected an unencrypted NCCH"
assert struct.unpack_from("<H", data, 0x112)[0] == 2, "unknown NCCH version"
partition = bytes(data[0x108:0x110])[::-1]


def encrypt(start, length, section):
    counter = partition + bytes([section]) + bytes(7)
    data[start:start + length] = subprocess.run(
        ["openssl", "enc", "-aes-128-ctr", "-nopad", "-K", "00" * 16, "-iv", counter.hex()],
        input=bytes(data[start:start + length]), stdout=subprocess.PIPE, check=True).stdout


exefs, exefs_size = (n * 0x200 for n in struct.unpack_from("<2I", data, 0x1A0))
assert struct.unpack_from("<I", data, 0x1B4)[0] == 0, "RomFS is not supported"
encrypt(0x200, 0x800, 1)
encrypt(exefs, exefs_size, 2)
data[0x18F] = data[0x18F] & ~4 | 1  # encrypted, fixed key
open(path, "wb").write(data)
