#!/usr/bin/env python3
"""Wraps the SDRAM part of the firmware into NANOMP3.BIN for the SD card: a 512-byte header
("NMP3", CRC-32 of the RAM image's code and constants, payload size, CRC-32 of the payload)
followed by the payload. The boot loader computes the CRC-32 of its own code and constants, so the
file only runs with the bitstream of the same build.
Usage: mkimage.py fw.bin xfw.bin NANOMP3.BIN ro_end_hex"""
import struct, sys, zlib
ram_f, payload_f, out, ro_end = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4], 16)
ram = open(ram_f, 'rb').read()[:ro_end]
data = open(payload_f, 'rb').read()
data += bytes((-len(data)) % 4)
hdr = struct.pack('<4sIII', b'NMP3', zlib.crc32(ram) & 0xffffffff, len(data), zlib.crc32(data) & 0xffffffff)
open(out, 'wb').write(hdr.ljust(512, b'\0') + data)
print(f'{out}: RAM image {ro_end} bytes (crc {zlib.crc32(ram) & 0xffffffff:08x}), payload {len(data)} bytes')
