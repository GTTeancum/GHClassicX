"""port/setup.dta and games.dta as text for the program, build/port/setup.h and games.h; and the save folder's picture, build/port/icon.h."""
import re
from pathlib import Path


def put(path, text):
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


for name in "setup", "games":
    lines = []
    for line in Path(f"port/{name}.dta").read_text().splitlines():
        if "\\" in line:
            raise SystemExit(f"{name}.dta: no backslashes")
        # A ; begins a comment, unless it is inside quotes.
        line = re.match(r'(?:[^";]|"[^"]*")*', line)[0].strip()
        if line:
            lines.append('"' + line.replace('"', '\\"') + '\\n"')
    put(Path(f"build/port/{name}.h"), "\n".join(lines) + "\n")
icon = Path("port/xbox_assets/TitleImage.xbx")
data = icon.read_bytes() if icon.exists() else b"\0"
put(Path("build/port/icon.h"), "\n".join(",".join(map(str, data[i:i + 32])) + "," for i in range(0, len(data), 32)) + "\n")
