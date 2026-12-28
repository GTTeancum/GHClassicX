"""Finish the program file: its own number, so that saves and menus know it, and what the Xbox's menus look for: the
game's name, its picture and its saves' picture. nxdk's cxbe has no option for those, so they are added as the retail
tools add them (inserted files in sections of their own, as in Perfect Dark X's NXDK_ICON.MD); they are never loaded with
the program.   xbe.py <default.xbe>"""
import hashlib
import struct
import sys
from pathlib import Path

NUMBER = 0x67684378  # as the save folder in port/xbox.c
HEADER = 56
INSERTED = 0x38
ASSETS = Path("port/xbox_assets")
parts = [(name, (ASSETS / file).read_bytes(), size) for name, file, size in (
    (b"$$XTINFO\0", "TitleInfo.txt", 0), (b"$$XTIMAGE\0", "TitleImage.xbx", 10240), (b"$$XSIMAGE\0", "SaveImage.xbx", 4096))]
for name, data, size in parts:
    if size and (len(data) != size or data[:4] != b"XPR0"):
        raise SystemExit(f"{name[:-1].decode()}: not a picture of {size} bytes")


def up(n, to):
    return n + to - 1 & ~(to - 1)


path = Path(sys.argv[1])
d = bytearray(path.read_bytes())
u32 = lambda at: struct.unpack_from("<I", d, at)[0]
base, head_size, image_size, cert, sections, table = (u32(a) for a in (0x104, 0x108, 0x10c, 0x118, 0x11c, 0x120))
table -= base
struct.pack_into("<I", d, cert - base + 8, NUMBER)
if any(d[u32(table + HEADER * i + 20) - base:][:2] == b"$$" for i in range(sections)):
    raise SystemExit("the menus' parts are in it already")

# The table of sections moves behind everything else in the header, then the new names and counters.
at = up(head_size, 16)
names = at + HEADER * (sections + len(parts))
counts = up(names + sum(len(name) for name, _, _ in parts), 2)
end = up(counts + 2 * (len(parts) + 1), 4)
first = min(u32(table + HEADER * i + 12) for i in range(sections))
if end > first or any(d[head_size:end]):
    raise SystemExit("no room in the header")
d[at:at + HEADER * sections] = d[table:table + HEADER * sections]
where = up(image_size, 0x1000)
for i, (name, data, _) in enumerate(parts):
    d += bytes(up(len(d), 0x1000) - len(d))
    d[names:names + len(name)] = name
    struct.pack_into("<9I20s", d, at + HEADER * (sections + i), INSERTED, base + where, len(data), len(d), len(data), base + names, 0,
                     base + counts + 2 * i, base + counts + 2 * i + 2, hashlib.sha1(data).digest())
    names += len(name)
    d += data
    where = up(where + len(data), 0x20)
d += bytes(up(len(d), 0x1000) - len(d))
struct.pack_into("<II", d, 0x108, end, where)
struct.pack_into("<II", d, 0x11c, sections + len(parts), base + at)
path.write_bytes(d)
print(f"number {NUMBER:08x}, {len(parts)} parts for the menus, header {end:x} of {first:x}")
