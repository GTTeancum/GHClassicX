"""Ask the Xbox what the game spends its time on: profile.py [seconds] [name to see callers of]"""
import bisect
import collections
import re
import struct
import sys
import time

from pathlib import Path

from xbox import Console, symbol

ROOT = Path(__file__).resolve().parent.parent


def main(seconds, about=None):
    names = {}
    for line in (ROOT / "build/port/whole/names.txt").read_text().splitlines():
        a, n = line.split(None, 1)
        names[f"_f_{a}"] = n
    code = []
    for m in re.finditer(r"^ 0001:\w+ +(\S+) +([0-9a-f]{16}) ", (ROOT / "build/port/xbox/sent.map").read_text(errors="replace"), re.M):
        code.append((int(m[2], 16), names.get(m[1], m[1])))
    code.sort()
    starts = [a for a, _ in code]

    def name(a):
        return code[bisect.bisect_right(starts, a) - 1][1] if a else "(waiting)"
    count = min(int(seconds * 1000), 8000)
    with Console() as x:
        flag = symbol("profiler")
        x.ask(f"setmem addr=0x{flag:x} data={struct.pack('<I', count).hex()}")
        while any(x.memory(flag, 4)):
            time.sleep(.2)
        at, = struct.unpack("<I", x.memory(symbol("samples"), 4))
        data = x.memory(at, count * 96)
    # What was seen running, for port/order.py to keep together.
    symbols = {b: s for s, b in ((m[1], int(m[2], 16)) for m in re.finditer(r"^ 0001:\w+ +(\S+) +([0-9a-f]{16}) ", (ROOT / "build/port/xbox/sent.map").read_text(errors="replace"), re.M))}
    with open(ROOT / "build/port/seen.txt", "a") as f:
        for i in range(count):
            for v in set(struct.unpack_from("<24I", data, i * 96)) - {0}:
                f.write(symbols[starts[bisect.bisect_right(starts, v) - 1]] + "\n")
    if about:  # the very places
        spots = collections.Counter(v for v in (struct.unpack_from('<I', data, i * 96)[0] for i in range(count)) if about in name(v))
        base = {n: a for a, n in reversed(code)}
        print('spots:', [(f'+{a - starts[bisect.bisect_right(starts, a) - 1]:x}', c) for a, c in spots.most_common(24)])
    rows = [[name(a) for a in struct.unpack_from("<24I", data, i * 96)] for i in range(count)]
    own, under = collections.Counter(r[0] for r in rows), collections.Counter(n for r in rows for n in set(r))
    for n, c in own.most_common(45):
        print(f"{c * 100 / count:5.1f}%  {under[n] * 100 / count:5.1f}% near  {n[:90]}")
    print("\nWith everything they call:")
    for n, c in under.most_common(75):
        print(f"{c * 100 / count:5.1f}%  {n[:90]}")
    if about:
        print()
        for n, c in collections.Counter(tuple(r[1:3]) for r in rows if about in r[0]).most_common(16):
            print(f"{c * 100 / count:5.1f}%  {' < '.join(v[:40] for v in n)}")


main(float(sys.argv[1]) if len(sys.argv) > 1 else 8, *sys.argv[2:3])
