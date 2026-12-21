#!/usr/bin/env python3
"""Makes main/beeb_logos.c: the coin and pool symbols as 32x32 one-colour pictures for the miner's small screen.
Usage: make_logos.py <Assets.xcassets of the Shbeeb Pool app> [preview.png]      Needs Pillow."""
import sys, pathlib
from PIL import Image, ImageDraw
A = pathlib.Path(sys.argv[1]); N = 32; BIG = 320
def load(p):
    im = Image.open(A / p).convert('RGBA'); return im.crop(im.getbbox()).resize((BIG, BIG), Image.LANCZOS)
def small(big): return big.resize((N, N), Image.BOX).point(lambda v: 255 if v >= 128 else 0)
def mask(im, test):
    m = Image.new('L', im.size); m.putdata([255 if test(*p) else 0 for p in im.getdata()]); return m
def disc_minus(symbol):  # a lit disc with the symbol cut out of it
    d = Image.new('L', (BIG, BIG)); ImageDraw.Draw(d).ellipse((0, 0, BIG - 1, BIG - 1), fill=255)
    d.paste(0, mask=symbol); return d
white = lambda r, g, b, a: a > 127 and min(r, g, b) > 200
out = {}
for c in ('btc', 'bch', 'xec'): out[c] = small(disc_minus(mask(load(f'coin-{c}.imageset/{c}.png'), white)))
bc2 = small(disc_minus(mask(load('coin-bc2.imageset/bc2.png'), white)))
d = ImageDraw.Draw(bc2)  # the red "II" stamp is too fine for this screen, so it is drawn by hand
d.rectangle((13, 14, 28, 28), fill=0); d.rectangle((14, 15, 27, 27), outline=255)
for x in (18, 22): d.rectangle((x, 18, x + 1, 24), fill=255)
d.line((16, 18, 25, 18), fill=255); d.line((16, 24, 25, 24), fill=255); out['bc2'] = bc2
dgb = load('coin-dgb.imageset/dgb.png')
out['dgb'] = small(mask(dgb, lambda r, g, b, a: a > 127 and (min(r, g, b) > 200 or b > 150)))
sh = mask(Image.open(A / 'Logo.imageset/logo.png').convert('RGBA'), lambda r, g, b, a: a > 127 and r > 150)
out['shbeeb'] = small(sh.crop(sh.getbbox()).resize((BIG, BIG), Image.LANCZOS))
c = ['// Made by beeb-release/make_logos.py. Black is what lights up on the screen.', '#include "lvgl.h"', '']
for k, im in out.items():
    px = ['0x00,0x00' if v else '0xff,0xff' for v in im.getdata()]
    c += [f'static const LV_ATTRIBUTE_MEM_ALIGN uint8_t {k}_map[] = {{'] + ['  ' + ','.join(px[i:i + N]) + ',' for i in range(0, N * N, N)] + ['};',
      f'const lv_image_dsc_t beeb_logo_{k} = {{ .header.cf = LV_COLOR_FORMAT_RGB565, .header.magic = LV_IMAGE_HEADER_MAGIC,',
      f'  .header.w = {N}, .header.h = {N}, .data_size = sizeof({k}_map), .data = {k}_map }};', '']
(pathlib.Path(__file__).parent.parent / 'main/beeb_logos.c').write_text('\n'.join(c))
if len(sys.argv) > 2:
    s = Image.new('L', (len(out) * 200, 200), 90)
    for i, im in enumerate(out.values()): s.paste(im.resize((192, 192), 0), (i * 200 + 4, 4))
    s.save(sys.argv[2])
