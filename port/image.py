"""Write the program as it sits in memory after loading, from 0x100000."""
import sys
from pathlib import Path
from translate import ROOT, load, struct
p, _ = load(sys.argv[1])
image = bytearray(max(va + n for va, _, n in p.loaded) - 0x100000)
for va, off, n in p.loaded:
    image[va - 0x100000:va - 0x100000 + n] = p.data[off:off + n]
Path(ROOT, "build/port/image.bin").write_bytes(image)
gp = struct.unpack_from("<I", p.data, p.sections[".reginfo"][4] + 20)[0]
Path(ROOT, "build/port/gp.txt").write_text(hex(gp))
print(len(image), hex(gp), hex(p.entry))
