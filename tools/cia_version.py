#!/usr/bin/env python3
"""The title version written in a .cia (its TMD), as FBI shows it.

usage: cia_version.py <file.cia>"""
import struct, sys


def align(n):
    return (n + 63) & ~63


with open(sys.argv[1], 'rb') as f:
    size, _, _, certs, ticket, _ = struct.unpack('<IHHIII', f.read(20))
    # the TMD: a 4 byte signature type and its RSA-2048 signature (0x140), then its header
    f.seek(align(size) + align(certs) + align(ticket) + 0x140 + 0x9C)
    v = struct.unpack('>H', f.read(2))[0]
print(f'title version {v} ({v >> 10}.{v >> 4 & 63}.{v & 15})')
