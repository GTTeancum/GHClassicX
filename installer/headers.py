"""The headers the PC port's CMake makes from its data files, for the installer.  headers.py <folder>"""
import re, sys, tomllib
from pathlib import Path
root, out = Path(__file__).resolve().parent.parent, Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)


def put(name, text):
    if not (out / name).exists() or (out / name).read_text(encoding="utf-8") != text:
        (out / name).write_text(text, encoding="utf-8")


scripts = {"GH1_SCRIPTS": "src/gh1/scripts.dta", "GH1_MENUS": "src/gh1/menus.dta", "GUITAR_COPY": "src/content/guitar_copy.dta"}
template = (root / "src/ui/dta/dta.h.in").read_text(encoding="utf-8")
values = {f"GHC_{k}_DTA": (root / v).read_text(encoding="utf-8") for k, v in scripts.items()}
put("dta.h", re.sub(r"@(\w+)@", lambda m: values.get(m[1], ""), template))
layout = (root / "src/gh1/flyingv_old_layout.bin").read_bytes()
put("flyingv_old_layout.h", (root / "src/gh1/flyingv_old_layout.h.in").read_text().replace(
    "@GHC_FLYINGV_OLD_LAYOUT@", ",".join(map(str, layout))))


def boots(serial):  # SLUS-21224 boots SLUS_212.24; a 360's title is as it is
    m = re.fullmatch(r"(\w{4})-(\d{3})(\d\d)", serial)
    return f"{m[1]}_{m[2]}.{m[3]}" if m else serial


known = tomllib.loads((root / "config/executables.toml").read_text(encoding="utf-8"))["release"]
put("releases.inc", "".join(f'{{"{r["game"]}", "{boots(r["serial"])}"}},\n' for r in known if r.get("role")))

put("brand.inc", ",".join(map(str, (root / "assets/brand/brand.bin").read_bytes())))  # tools/brand.py
