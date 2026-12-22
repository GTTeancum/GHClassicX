"""Copy GH2's own files off the disc image, byte for byte.  extract.py <image> <folder>"""
import shutil, sys
from pathlib import Path
from translate import ROOT, load  # noqa: F401  (load sets up the disc reader's path)
from translate import open_volume
v = open_volume(sys.argv[1])
for name, size, start in v.files:
    if not name.upper().startswith("GEN"):
        continue
    out = Path(sys.argv[2], *name.replace("\\", "/").split("/"))
    if out.exists() and out.stat().st_size == size:
        continue
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "wb") as f:
        for at in range(0, size, 8 << 20):
            f.write(v.read(start, at, min(8 << 20, size - at)))
    print(name, size, flush=True)
