"""Fetch the last recording from the Xbox and make a video of it: film.py <out.mp4>

Each picture stands for exactly as long as it did on the screen, on a 60 Hz
grid, beside the sound that was played."""
import struct
import subprocess
import sys
from pathlib import Path

from xbox import Console

FOLDER = Path(__file__).resolve().parent.parent / "build/port/film"
SIZE = 512 * 384 * 2


def main(out):
    FOLDER.mkdir(exist_ok=True)
    with Console() as x:
        for name in ("times.raw", "sound.raw", "video.raw"):
            (FOLDER / name).write_bytes(x.get(name))
    data = (FOLDER / "times.raw").read_bytes()
    rate, sound, *times = struct.unpack(f"<{len(data) // 8}Q", data)
    start, end = max(times[0], sound), times[-1]
    length = min((end - start) / rate, ((FOLDER / "sound.raw").stat().st_size / 192000) - (start - sound) / rate)
    gaps = [round((b - a) / rate * 59.94) for a, b in zip(times, times[1:])]
    print(f"{length:.1f} s, {len(times)} pictures, {len(times) / ((end - times[0]) / rate):.1f} a second; refreshes each stood for:",
          {n: gaps.count(n) for n in sorted(set(gaps))})
    ffmpeg = subprocess.Popen(
        ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb565le", "-s", "512x384", "-r", "60000/1001", "-i", "-",
         "-ss", f"{(start - sound) / rate:.4f}", "-f", "s16le", "-ar", "48000", "-ac", "2", "-i", str(FOLDER / "sound.raw"),
         "-t", f"{length:.3f}", "-vf", "scale=960:720:flags=lanczos", "-c:v", "libx264", "-crf", "16", "-preset", "fast", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "256k", out],
        stdin=subprocess.PIPE)
    with open(FOLDER / "video.raw", "rb") as f:
        at, held = -1, b""
        for n in range(int(length * 60000 / 1001)):
            now = start + (n + .5) * 1001 / 60000 * rate
            while at + 1 < len(times) and times[at + 1] <= now:
                at += 1
                held = f.read(SIZE)
            ffmpeg.stdin.write(held)
    ffmpeg.stdin.close()
    sys.exit(ffmpeg.wait())


main(sys.argv[1])
