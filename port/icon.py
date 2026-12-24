"""The game's picture for the Xbox's menus: 128 x 128 from the cover, packed as the chip's textures are (DXT1) behind a
resource header. The result stays with the cover, outside the repository; without it the game has no picture.

    python -B port/icon.py"""
import struct
import sys
from pathlib import Path
import numpy as np
from PIL import Image

SIZE = 128


def rgb565(c):
    c = np.clip(np.rint(np.asarray(c) * (31 / 255, 63 / 255, 31 / 255)), 0, (31, 63, 31)).astype(int)
    return int(c[0] << 11 | c[1] << 5 | c[2])


def rgb888(v):
    r, g, b = v >> 11, v >> 5 & 63, v & 31
    return np.array([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2], float)


def block(px):  # 16 colours; the best pair of ends found by a few rounds of least squares
    best = None
    mean = px.mean(0)
    axis = np.linalg.svd(px - mean)[2][0]
    along = (px - mean) @ axis
    ends = [mean + axis * along.max(), mean + axis * along.min()]
    for _ in range(6):
        a, b = rgb565(ends[0]), rgb565(ends[1])
        if a < b:
            a, b = b, a
        if a == b:
            a, b = (a, a - 1) if a else (1, 0)
        ca, cb = rgb888(a), rgb888(b)
        table = np.array([ca, cb, (2 * ca + cb) / 3, (ca + 2 * cb) / 3])
        d = ((px[:, None] - table) ** 2).sum(2)
        pick = d.argmin(1)
        error = d.min(1).sum()
        if best is None or error < best[0]:
            best = error, a, b, pick
        w = np.array([1, 0, 2 / 3, 1 / 3])[pick]
        ends = np.linalg.lstsq(np.stack([w, 1 - w], 1), px, rcond=None)[0]
    _, a, b, pick = best
    return struct.pack("<HHI", a, b, sum(int(p) << 2 * i for i, p in enumerate(pick)))


def unpack(data):
    out = np.zeros((SIZE, SIZE, 3), np.uint8)
    for n in range(len(data) // 8):
        a, b, bits = struct.unpack_from("<HHI", data, n * 8)
        ca, cb = rgb888(a), rgb888(b)
        table = [ca, cb, (2 * ca + cb) / 3, (ca + 2 * cb) / 3]
        for i in range(16):
            out[n // 32 * 4 + i // 4, n % 32 * 4 + i % 4] = table[bits >> 2 * i & 3]
    return Image.fromarray(out)


def main():
    cover = Image.open("assets/box_art/front_1500.jpg").convert("RGB")
    picture = cover.crop((0, 164, 1100, 1264)).resize((SIZE, SIZE), Image.LANCZOS)
    px = np.asarray(picture, float)
    data = b"".join(block(px[y:y + 4, x:x + 4].reshape(16, 3)) for y in range(0, SIZE, 4) for x in range(0, SIZE, 4))
    head = struct.pack("<4sII", b"XPR0", 2048 + len(data), 2048)
    # A texture of 2 to the 7th each way, one level, format 0x0c.
    head += struct.pack("<IIIIII", 0x00040001, 0, 0, 0x00010c29 | 7 << 20 | 7 << 24, 0, 0xffffffff)
    Path("assets/box_art/icon.xbx").write_bytes(head.ljust(2048, b"\xad") + data)
    if len(sys.argv) > 1:
        unpack(data).save(sys.argv[1])


main()
