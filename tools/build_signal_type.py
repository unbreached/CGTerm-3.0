"""Bake native-size Latin-1 glyphs. Usage: python tools/build_signal_type.py FONT_DIR

Use freetype-py with FreeType 2.13.2. The variable TTFs are from
ofl/inter and ofl/jetbrainsmono at
https://github.com/google/fonts/tree/ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9
This build tool is optional. The installed app only reads the bundled BMP.
"""
import struct
import sys
from pathlib import Path
import freetype as ft

FACES = (("Inter[opsz,wght]", 465), ("Inter[opsz,wght]", 625),
         ("JetBrainsMono[wght]", 440), ("JetBrainsMono[wght]", 640))
SIZES = [*range(5, 33), 34, 36, 38, 40, 44, 48, 54, 60, 68, 76, 80]
WIDTH = 2048
# First row holds format and sizes. Each glyph has a 10-byte directory
# entry followed (after the entire directory) by its tight coverage mask.
metadata = bytearray(b'CGT2' + bytes([len(SIZES), *SIZES])).ljust(WIDTH, b'\0')
directory = bytearray()
coverage = bytearray()
start = WIDTH + len(SIZES) * len(FACES) * 192 * 10
for name, weight in FACES:
    face = ft.Face(str(Path(sys.argv[1]) / (name + '.ttf')))
    for size in SIZES:
        axes = [min(32, max(14, size)), weight] if name.startswith('Inter') else [weight]
        face.set_var_design_coords(axes)
        face.set_pixel_sizes(0, size)
        for code in (*range(32, 127), 127, *range(160, 256)):
            face.load_char('?' if code == 127 else chr(code), ft.FT_LOAD_RENDER | ft.FT_LOAD_TARGET_LIGHT)
            glyph = face.glyph
            bmp = glyph.bitmap
            assert bmp.pitch == bmp.width
            advance = round(glyph.linearHoriAdvance / 1024)  # 1/64 px
            directory += struct.pack('<IHBBbb', start + len(coverage), advance,
                                     bmp.width, bmp.rows, glyph.bitmap_left, glyph.bitmap_top)
            coverage += bytes(bmp.buffer)
pixels = metadata + directory + coverage
pixels += bytes(-len(pixels) % WIDTH)
height = len(pixels) // WIDTH
assert height < 16384
palette = b''.join(bytes([v, v, v, 0]) for v in range(256))
bmp = struct.pack('<2sIHHI', b'BM', 1078 + len(pixels), 0, 0, 1078)
bmp += struct.pack('<IiiHHIIiiII', 40, WIDTH, height, 1, 8, 0, len(pixels), 2835, 2835, 256, 256)
data = b''.join(pixels[i:i+WIDTH] for i in range(len(pixels)-WIDTH, -1, -WIDTH))
Path('assets/fonts/signal.bmp').write_bytes(bmp + palette + data)
