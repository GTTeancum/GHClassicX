"""Hold the film decoder against ffmpeg's: film_check.py <folder of .m2v> [pictures]   (build/port/film_check.exe made from film_check.c and film.c)"""
import subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np

def one(path):
    n, out = int(sys.argv[2]) if len(sys.argv) > 2 else 300, path.with_suffix(".ours.yuv")
    said = subprocess.run([str(Path("build/port/film_check.exe").resolve()), str(path), str(n), str(out)], capture_output=True, text=True).stdout.strip()
    size = 640 * 448 * 3 // 2
    theirs = subprocess.run(["ffmpeg", "-v", "error", "-idct", "faani", "-i", str(path), "-frames:v", str(n), "-fps_mode", "passthrough", "-f", "rawvideo", "-pix_fmt", "yuv420p", "-"], capture_output=True).stdout
    a, b = np.fromfile(out, np.uint8), np.frombuffer(theirs, np.uint8)
    out.unlink()
    k = min(len(a), len(b)) // size
    d = np.abs(a[:k * size].astype(np.int16) - b[:k * size]).reshape(k, size)
    return f"{path.stem}: {said}; {k} compared, worst {d.max()}, off by more than 1: {(d > 1).mean():.2e}, off at all: {(d > 0).mean():.2e}, first bad picture {next((i for i in range(k) if d[i].max() > 3), None)}"

with ThreadPoolExecutor(5) as pool:
    for line in pool.map(one, sorted(Path(sys.argv[1]).glob("*.m2v"))):
        print(line)
