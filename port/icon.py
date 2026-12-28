"""The game's pictures for the Xbox's menus, from the cover: 128 x 128 for the game and 64 x 64 for its saves, packed as
the chip's textures are (DXT1) behind a resource header. The cover stays outside the repository; the results are in it, so
every copy builds with them.

    python -B port/icon.py [preview.png]"""
import struct
import sys
from pathlib import Path
import numpy as np
from PIL import Image

PLACE = Path("port/xbox_assets")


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


def unpack(data, size):
    out = np.zeros((size, size, 3), np.uint8)
    for n in range(len(data) // 8):
        a, b, bits = struct.unpack_from("<HHI", data, n * 8)
        ca, cb = rgb888(a), rgb888(b)
        table = [ca, cb, (2 * ca + cb) / 3, (ca + 2 * cb) / 3]
        for i in range(16):
            out[n // (size // 4) * 4 + i // 4, n % (size // 4) * 4 + i % 4] = table[bits >> 2 * i & 3]
    return Image.fromarray(out)


def pack(cover, name, power):
    size = 1 << power
    px = np.asarray(cover.resize((size, size), Image.LANCZOS), float)
    data = b"".join(block(px[y:y + 4, x:x + 4].reshape(16, 3)) for y in range(0, size, 4) for x in range(0, size, 4))
    head = struct.pack("<4sII", b"XPR0", 2048 + len(data), 2048)
    # A texture of 2 to the power each way, one level, format 0x0c.
    head += struct.pack("<IIIIII", 0x00040001, 0, 0, 0x00010c29 | power << 20 | power << 24, 0, 0xffffffff)
    (PLACE / name).write_bytes(head.ljust(2048, b"\xad") + data)
    return unpack(data, size)


def main():
    cover = Image.open("assets/box_art/front_1500.jpg").convert("RGB").crop((0, 164, 1100, 1264))
    game, save = pack(cover, "TitleImage.xbx", 7), pack(cover, "SaveImage.xbx", 6)
    if len(sys.argv) > 1:
        both = Image.new("RGB", (208, 128))
        both.paste(game, (0, 0))
        both.paste(save, (136, 0))
        both.save(sys.argv[1])


main()
