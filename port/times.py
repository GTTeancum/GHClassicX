"""The last 250 pictures one by one: times.py [how many]"""
import struct
import sys

from xbox import Console, symbol

with Console() as x:
    data = x.memory(symbol("gpu_times"), 256 * 32)
rows = sorted(struct.iter_unpack("<8I", data))[2:-6]
print("picture  game  wait  draw  draws triangles  chip  screen")
for r in rows[-int(sys.argv[1]) if len(sys.argv) > 1 else 0:]:
    print("%7d %5d %5d %5d %5d %6d %5d  %07x%s" % (*r, "  <" if r[1] + r[3] > 16683 or r[6] > 16683 else ""))
print("over a refresh:", sum(r[1] + r[3] > 16683 or r[6] > 16683 for r in rows), "of", len(rows))
