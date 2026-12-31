#!/usr/bin/env python3
"""addthumbs.py <ibarabook.dat> <out.dat>: mkbook.py's file with the launcher GALLERY's thumbnails (test 206) at its end:
the entry THUMBS, one JPEG of 13 x 8 cells of 94 x 141, cell n - 1 = page n (its H entry made smaller), the cells after
the last page black (the launcher draws its own pages' there). A THUMBS already there is replaced. Needs Pillow."""
import io
import struct
import sys

from PIL import Image

CW, CH, COLS, ROWS = 94, 141, 13, 8  # launcher.c's TH_*

src, dst = sys.argv[1:]
d = open(src, "rb").read()
magic, version, count = struct.unpack(">4sII", d[:12])
assert (magic, version) == (b"IBWB", 1)
ent = [struct.unpack_from(">28sIIHHI", d, 12 + 44 * i) for i in range(count)]
assert all(e[1] + e[2] <= len(d) for e in ent), "the file is cut short"
ent = [(e[0].rstrip(b"\0"), d[e[1]:e[1] + e[2]], *e[3:]) for e in ent if e[0].rstrip(b"\0") != b"THUMBS"]
sheet = Image.new("RGB", (CW * COLS, CH * ROWS))
pages = 0
for name, data, w, h, kind in ent:
    if name[:1] == b"H" and name[1:].isdigit():
        n = int(name[1:]) - 1
        sheet.paste(Image.open(io.BytesIO(data)).convert("RGB").resize((CW, CH), Image.LANCZOS),
                    (n % COLS * CW, n // COLS * CH))
        pages += 1
b = io.BytesIO()
sheet.save(b, "JPEG", quality=92, subsampling=0, optimize=True)
ent.append((b"THUMBS", b.getvalue(), sheet.width, sheet.height, 1))
out = bytearray(12 + 44 * len(ent))
struct.pack_into(">4sII", out, 0, magic, version, len(ent))
for i, (name, data, w, h, kind) in enumerate(ent):
    out += bytes(-len(out) % 16)
    struct.pack_into(">28sIIHHI", out, 12 + 44 * i, name, len(out), len(data), w, h, kind)
    out += data
open(dst, "wb").write(out)
print("%d pages, THUMBS %d bytes, the file %d (was %d)" % (pages, len(b.getvalue()), len(out), len(d)))
