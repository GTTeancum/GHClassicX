"""Print translated functions by address or name, with called names filled in."""
import glob, re, sys
from pathlib import Path
G = Path(__file__).resolve().parent.parent / "build/port/gen"
if "-whole" in sys.argv:  # include the functions replaced natively
    sys.argv.remove("-whole")
    G = G.parent / "whole"
names = dict(l.rstrip("\n").split(" ", 1) for l in open(G / "names.txt"))
text = "".join(open(f).read() for f in sorted(glob.glob(str(G / "code_*.c"))))
limit = 400
for want in sys.argv[1:]:
    if want.startswith("-n"):
        limit = int(want[2:]); continue
    for a in [a for a, n in names.items() if want in (a, n)]:
        i = text.find(f"void f_{a}(void) {{\n")
        e = text.find("\n// ", i)
        body = text[i:e].split("\n")[2:2 + limit]
        print("==", a, names[a])
        for l in body:
            l = re.sub(r"R\.(r|f)\[\d+\] = [rf]\d+; ?|r[23] = R\.r\[[23]\]; ?|f0 = R\.f\[0\]; ?", "", l)
            print(re.sub(r"f_([0-9a-f]{8})\(\)", lambda m: names.get(m[1], m[0]) + "()", l)[:180])
