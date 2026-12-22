"""Turn what profile.py saw running into port/order.txt: the busy functions, busiest first.

The linker adds the leading underscore itself and puts them side by side, so the processor finds them in its caches
instead of in 9 MB of code.
"""
import collections
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
seen = collections.Counter((ROOT / "build/port/seen.txt").read_text().split())
(ROOT / "port/order.txt").write_text("".join(f"{n[1:]}\n" for n, c in seen.most_common() if c > 1), newline="\n")
print(len(seen), "functions seen")
