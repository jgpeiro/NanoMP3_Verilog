#!/usr/bin/env python3
"""Splits a flat binary into the four byte lanes of the SoC RAM (prefix0.hex .. prefix3.hex),
one hex byte per line, padded with zeros to the RAM size. Usage: bin2lanes.py fw.bin prefix bytes"""
import sys
data = open(sys.argv[1], 'rb').read()
size = int(sys.argv[3])
if len(data) > size:
    sys.exit(f'image is {len(data)} bytes, RAM is {size}')
data = data + bytes(size - len(data))
for lane in range(4):
    with open(f'{sys.argv[2]}{lane}.hex', 'w') as f:
        f.write('\n'.join(f'{b:02x}' for b in data[lane::4]) + '\n')
print(f'{sys.argv[1]}: {len(open(sys.argv[1], "rb").read())} of {size} bytes')
