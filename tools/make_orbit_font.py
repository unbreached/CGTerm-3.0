#!/usr/bin/env python3
"""Render Orbit's antialiased 8x16 ASCII sheet using ImageMagick and Roboto Mono.
Usage: python3 tools/make_orbit_font.py path/to/RobotoMono-Medium.ttf
"""
import struct
import subprocess
import sys
from pathlib import Path

raw = bytearray(128 * 256)
for code in range(32, 127):
    glyph = subprocess.check_output([
        'magick', '-size', '8x16', 'xc:black', '-fill', 'white',
        '-font', sys.argv[1], '-pointsize', '13', '-gravity', 'northwest',
        '-annotate', '+0+0', chr(code), '-colorspace', 'gray', '-depth', '8', 'gray:-',
    ])
    assert len(glyph) == 128
    for y in range(16):
        offset = ((code // 16) * 16 + y) * 128 + (code % 16) * 8
        raw[offset:offset+8] = glyph[y*8:(y+1)*8]
palette = b''.join(bytes([i, i, i, 0]) for i in range(256))
pixels = b''.join(raw[y*128:(y+1)*128] for y in range(255, -1, -1))
header = struct.pack('<2sIHHI', b'BM', 1078 + len(pixels), 0, 0, 1078)
header += struct.pack('<IiiHHIIiiII', 40, 128, 256, 1, 8, 0, len(pixels), 2835, 2835, 256, 256)
Path('assets/fonts/orbit-ui.bmp').write_bytes(header + palette + pixels)
