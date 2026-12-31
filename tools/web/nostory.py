#!/usr/bin/env python3
"""nostory.py <ibaraweb.dat> <out.dat>: the file without STORY's entries (st.*, story.idx); the others' bytes unchanged.
Test 206: the launcher has no STORY any more, the games' STAGE MAP reads the rest. Format: source/webdat.h (IBWB)."""
import struct
import sys

src, dst = sys.argv[1:]
d = open(src, "rb").read()
magic, version, count = struct.unpack(">4sII", d[:12])
assert (magic, version) == (b"IBWB", 1)
old = [struct.unpack_from(">28sIIHHI", d, 12 + 44 * i) for i in range(count)]
new = [e for e in old if not e[0].startswith(b"st.") and e[0].rstrip(b"\0") != b"story.idx"]
out = bytearray(12 + 44 * len(new))
struct.pack_into(">4sII", out, 0, magic, version, len(new))
for i, (name, off, size, w, h, kind) in enumerate(new):
    out += bytes(-len(out) % 16)
    struct.pack_into(">28sIIHHI", out, 12 + 44 * i, name, len(out), size, w, h, kind)
    out += d[off:off + size]
open(dst, "wb").write(out)
print("%d entries -> %d, %d bytes: %s" % (count, len(new), len(out), " ".join(e[0].rstrip(b"\0").decode() for e in new)))
