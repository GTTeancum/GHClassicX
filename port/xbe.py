"""Finish the program file: its own number, so that saves and menus know it, and its picture as the part the Xbox's
menus look for. The picture is never loaded with the program.   xbe.py <default.xbe>"""
import struct
import sys
from pathlib import Path

NUMBER = 0x67684378  # as the save folder in port/xbox.c
path = Path(sys.argv[1])
d = bytearray(path.read_bytes())
u32 = lambda at: struct.unpack_from("<I", d, at)[0]
base, head_size, image_size, cert, sections, table = (u32(a) for a in (0x104, 0x108, 0x10c, 0x118, 0x11c, 0x120))
picture = Path("assets/box_art/icon.xbx")
picture = picture.read_bytes() if picture.exists() else b""
name = b"$$XTIMAGE\0"
struct.pack_into("<I", d, cert - base + 8, NUMBER)
if not picture:
    path.write_bytes(d)
    sys.exit(print(f"number {NUMBER:08x}, no picture"))
size = 56 * (sections + 1)
at = head_size + 3 & ~3  # the table moves behind everything else in the header
end = (at + size + len(name) + 1 & ~1) + 4
first = min(u32(table - base + 56 * i + 12) for i in range(sections))
if end > first:
    raise SystemExit("no room in the header")
raw = len(d) + 0xfff & ~0xfff
d += b"\0" * (raw - len(d)) + picture
d += b"\0" * (-len(d) & 0xfff)
d[at:at + 56 * sections] = d[table - base:table - base + 56 * sections]
names = at + size
counts = names + len(name) + 1 & ~1
d[names:names + len(name)] = name
struct.pack_into("<HH", d, counts, 0, 0)
where = base + (image_size + 0x1f & ~0x1f)
struct.pack_into("<9I", d, at + 56 * sections, 0, where, len(picture), raw, len(picture), base + names, 0, base + counts, base + counts + 2)
struct.pack_into("<I", d, 0x108, end)
struct.pack_into("<II", d, 0x11c, sections + 1, base + at)
path.write_bytes(d)
print(f"number {NUMBER:08x}, picture at {raw:x}, header {end:x} of {first:x}")
