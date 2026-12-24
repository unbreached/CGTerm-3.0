"""Rebuild the pre-rendered bitmap strikes. Requires Pillow and the inputs
listed in assets/fonts/Board-fonts.txt, under the directory passed here."""
from pathlib import Path
import io
import re
import sys
import zipfile
from PIL import Image, ImageDraw, ImageFont

root = Path(sys.argv[1])
assets = Path('assets/fonts')
pc = zipfile.ZipFile(root / 'pc.zip')
# Slots match profiles.h, with a second C64 Pro page for upper/graphics.
atlas = Image.new("P", (256 * 9, 16 * 16))
atlas.putpalette([0, 0, 0, 255, 255, 255] + [0] * 762)
draw = ImageDraw.Draw(atlas)
controls = " ☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼"
for slot, face, height in [(1, 'VGA_8x16', 16), (11, 'VGA_9x16', 16),
                           (12, 'EGA_8x8', 8), (13, 'EGA_8x14', 14), (14, 'CGA', 8)]:
    path = next(p for p in pc.namelist() if p.endswith('/Px437_IBM_' + face + '.ttf'))
    f = ImageFont.truetype(io.BytesIO(pc.read(path)), 16 if height == 14 else height)
    for c in range(256):
        text = controls[c] if c < 32 else '⌂' if c == 127 else bytes([c]).decode('cp437')
        if c != 255:
            draw.text((9*c, 16*slot), text, font=f, fill=1)
    assert atlas.getpixel((9*219+7, 16*slot+height-1))
f = ImageFont.truetype(assets / 'C64_Pro_Mono-STYLE.ttf', 8)
for slot, base in [(2, 0xef00), (15, 0xee00)]:
    for c in range(256):
        draw.text((9*c, 16*slot), chr(base+c), font=f, fill=1)


def bits(slot, data, height):
    assert len(data) == 256 * height
    for i, mask in enumerate(data):
        for x in range(8):
            atlas.putpixel((9*(i//height)+x, 16*slot+i % height), (mask >> (7-x)) & 1)


for i, face in enumerate(['topaz_500_plus', 'microknight_plus', 'topaz_500', 'microknight', 'mosoul']):
    path = root / 'libansilove/src/fonts' / ('font_amiga_' + face + '.h')
    rows = bytes(int(b, 16) for b in re.findall('0x[0-9a-fA-F]{2}', path.read_text()))
    # Undo the 2x line doubling used for 8x16 ANSI art.
    bits(3+i, rows[::2], 8)
# The public packages use freely distributable strikes for the Atari modes.
# Copy into dedicated slots so local rebuilds can still use original PSFs.
if '--local-atari' in sys.argv[2:]:
    for i, face in enumerate(['atari-st-8x16', 'atari-st-8x8', 'Atari_ATASCII']):
        data = (root / (face + '.psf')).read_bytes()
        assert data[:4] == bytes.fromhex("72b54a86")
        bits(8+i, data[32:], 16 if not i else 8)
else:
    # ST shares most printable ASCII and the first accented range with DOS.
    # Special graphics and some extended characters are approximations.
    for dest, source in [(8, 1), (9, 12)]:
        atlas.paste(atlas.crop((0, source*16, atlas.width, source*16+16)), (0, dest*16))

    # ATASCII is indexed by wire byte, with inverse video in the high bit.
    shapes = [3, 195, 222, 217, 180, 191, 220, 223, 220, 205, 220, 220,
              205, 223, 220, 220, 5, 218, 196, 197, 250, 220, 221, 193,
              194, 221, 192, 27, 24, 25, 27, 26]
    symbols = {0x60: 4, 0x7b: 6, 0x7d: 182, 0x7e: 17, 0x7f: 16}
    for c in range(256):
        index = c & 127
        code = shapes[index] if index < 32 else symbols.get(index, index)
        for y in range(8):
            for x in range(8):
                ink = atlas.getpixel((9*code+x, 16*12+y))
                atlas.putpixel((9*c+x, 16*10+y), ink ^ (c >> 7))
atlas.save(assets / 'boards.bmp')
