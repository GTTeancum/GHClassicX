"""Build every variant of mesh.vs.cg into build/port/programs.h."""
import os, re, subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import pack
ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build/port/programs.h"
SOURCE = ROOT / "port/mesh.vs.cg"
CG, ASM = "C:/nxdk/tools/cg/win/cgc.exe", "C:/nxdk/tools/vp20compiler/vp20compiler.exe"

def build(i):
    unlit = i >= 40
    bones, point, generate = (i % 5, 0, (i - 40) // 5) if unlit else (i % 5, i // 5 % 2, i // 10)
    path = ROOT / f"build/port/mesh{i}.vp"
    env = dict(os.environ, TMP=str(path.parent), TEMP=str(path.parent))
    subprocess.run([CG, "-profile", "vp20", f"-DBONES={bones}", f"-DPOINT_LIGHT={point}", f"-DTEXGEN={generate}", f"-DUNLIT={int(unlit)}",
                    "-o", str(path), str(SOURCE)], check=True, capture_output=True, env=env)
    text = path.read_text()
    constants = [(int(n), v.split()) for n, v in re.findall(r"#const c\[(\d+)\] = (.*)", text)]
    lines = [l for l in text.splitlines() if l.strip() and l[0] != "#"]
    assert lines[-1] == "END" and all(n >= 32 for n, _ in constants)
    path.write_text("\n".join(lines) + "\n")
    words = subprocess.run([ASM, str(path)], check=True, capture_output=True, text=True, env=env).stdout
    path.unlink()
    rows = re.findall(r"^(?:0x[0-9a-f]{8},\s*){4}$", words, re.M)
    assert 0 < len(rows) <= 136, (i, words[:300])
    rows = pack.pack([[int(v, 16) for v in re.findall(r"0x[0-9a-f]{8}", r)] for r in rows], i)
    return ["    " + ", ".join(f"0x{v:08x}" for v in r) + "," for r in rows], constants

if not OUT.exists() or OUT.stat().st_mtime < max(p.stat().st_mtime for p in (SOURCE, Path(__file__), Path(pack.__file__))):
    with ThreadPoolExecutor(8) as pool:
        built = list(pool.map(build, range(60)))
    values = max((c for _, c in built), key=lambda c: sum(len(v) for _, v in c))
    for _, c in built:  # every program must agree with the one set that gets loaded
        assert all(n == m and w[:len(v)] == v for (n, v), (m, w) in zip(c, values)) and len(c) <= len(values)
    text = "// From port/mesh.vs.cg by port/shaders.py: bones + 5 * point light + 10 * texture generation; from 40 without lights: bones + 5 * texture generation.\n"
    for i, (rows, _) in enumerate(built):
        text += f"static const unsigned program{i}[] = {{\n" + "\n".join(rows) + "\n};\n"
    text += "static const struct { const unsigned* words; unsigned count; } programs[60] = {" + ", ".join(
        f"{{program{i}, {len(r)}}}" for i, (r, _) in enumerate(built)) + "};\n"
    text += f"enum {{ LITERAL = {values[0][0]}, LITERALS = {len(values)} }};\nstatic const float literals[][4] = {{" + ", ".join(
        "{" + ", ".join((v + ["0"] * 4)[:4]) + "}" for _, v in values) + "};\n"
    OUT.write_text(text)
    print("largest program", max(len(r) for r, _ in built), "literals", values)
