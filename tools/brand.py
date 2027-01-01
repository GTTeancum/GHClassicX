#!/usr/bin/env python3
"""The name Guitar Hero Classic over GH2's own in its pictures: assets/brand/brand.bin, which the installer paints on them
(installer/prepare.cpp, addBrand).

    tools/brand.py [--logo]          the patches, from assets/brand/logo.png
    tools/brand.py --logo            first that picture again, out of the box art (docs/artwork)

A patch holds no pixel of the game's: paint of ours, and places to copy from elsewhere in the same picture. What it does not
touch stays as the disc has it, and what it paints takes the nearest of the picture's own colours.

brand.bin: "GHCB", the size unpacked, then zlib: a count and for each its scene, its Tex (length first, each), and layers:
0, x y w h, w*h of RGBA; or 1, x y w h, from x y, step x y (0 repeats one column or row), w*h of how much. All 16 bits but
the lengths and counts, 32, and the bytes."""
import base64, io, re, struct, sys, zlib
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
HOME = ROOT / "assets" / "brand"


def logo():
    """The box art's letters, and round them an outline of our own, as spiked as they are."""
    from scipy import ndimage as nd
    svg = (ROOT / "docs/artwork/Guitar-Hero-Classic-Xbox-Front.svg").read_text()
    front = Image.open(io.BytesIO(base64.b64decode(re.search(r"base64,([^\"]+)", svg)[1]))).convert("RGB")
    a = np.asarray(front.crop((140, 135, 1010, 880))).astype(int)
    most, least = a.max(2), a.min(2)
    bright = (most > 90) & (most - least < 40)
    bright[560:, 714:] = False  # the last C's neighbour, somebody's hair
    parts, n = nd.label(bright)
    letters = np.zeros(bright.shape, bool)
    for i, (y, x) in enumerate(nd.find_objects(parts), 1):
        if (parts[y, x] == i).sum() > 1200 and y.start > 0 and x.start > 0 and x.stop < bright.shape[1] and y.stop < bright.shape[0]:
            letters |= parts == i
    near = nd.binary_dilation(letters, iterations=3)
    ink = np.where(near, np.clip((most - 20) / 150, 0, 1), 0)
    ink[nd.binary_erosion(letters, iterations=2)] = 1
    yy, xx = np.mgrid[-24:25, -24:25]
    pen = (np.hypot(xx, yy) <= 13) | (abs(xx) + abs(yy) * 1.0 <= 21)
    out = nd.binary_dilation(letters, pen)
    out = nd.binary_fill_holes(nd.binary_closing(np.pad(out, 30), np.hypot(xx, yy) <= 14)[30:-30, 30:-30])
    rgb = (a * ink[..., None]).clip(0, 255)
    im = Image.fromarray(np.dstack([rgb, nd.gaussian_filter(out.astype(float), 1) * 255]).astype("u1"), "RGBA")
    im.crop(im.getbbox()).save(HOME / "logo.png", optimize=True)


def paint(im, x, y):
    im = im.convert("RGBA")
    l, t, r, b = im.getchannel("A").getbbox()
    return struct.pack("<B4H", 0, x + l, y + t, r - l, b - t) + im.crop((l, t, r, b)).tobytes()


def copy(x, y, w, h, sx, sy, kx=1, ky=1, soft=0):
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rectangle((soft, soft, w - 1 - soft, h - 1 - soft), fill=255)
    return struct.pack("<B8H", 1, x, y, w, h, sx, sy, kx, ky) + (mask.filter(ImageFilter.BoxBlur(soft)) if soft else mask).tobytes()


def fitted(width, shade=None, white=255, black=0, halo=None, tall=1.0):
    """The logo that wide; its grey edges in another colour, its white and black as the picture's paper has them, a line round it."""
    a = np.asarray(Image.open(HOME / "logo.png")).astype(float)
    rgb, alpha = a[..., :3], a[..., 3] / 255
    v = rgb.max(2)
    if shade:  # below white is the edge: the letters' grey stands at about 200
        edge = np.clip((250 - v) / 40, 0, 1) * np.clip(v / 190, 0, 1)
        rgb = rgb * (1 - edge[..., None]) + np.array(shade) * edge[..., None]
    rgb = black + rgb * (white - black) / 255
    im = Image.fromarray(np.dstack([rgb, alpha * 255]).clip(0, 255).astype("u1"), "RGBA")
    k = width / im.width
    im = im.resize((width, round(im.height * k * tall)), Image.LANCZOS)
    if halo:
        colour, wide = halo
        big = Image.new("RGBA", (im.width + 2 * wide + 2, im.height + 2 * wide + 2))
        big.alpha_composite(im, (wide + 1, wide + 1))
        ring = Image.new("L", (big.width * 4, big.height * 4), 0)
        ring.paste(big.getchannel("A").resize(ring.size, Image.LANCZOS))
        ring = ring.filter(ImageFilter.MaxFilter(8 * wide + 1)).resize(big.size, Image.LANCZOS)
        under = Image.new("RGBA", big.size, colour + (0,))
        under.putalpha(ring)
        under.alpha_composite(big)
        im = under
    return im


# CLASSIC as the notebook's owner would: outlined in pen, all points. Each letter's closed lines, 100 high, and its width.
SCRAWL = {
    "C": (62, [[(60, 4), (2, 22), (6, 84), (22, 104), (64, 82), (58, 70), (28, 84), (18, 74), (16, 32), (56, 20)]]),
    "L": (50, [[(4, -6), (20, 0), (18, 74), (52, 62), (60, 76), (4, 104)]]),
    "A": (58, [[(30, -14), (62, 104), (46, 92), (40, 66), (20, 70), (10, 112), (-4, 98)], [(30, 22), (36, 52), (23, 55)]]),
    "S": (54, [[(56, -4), (4, 20), (8, 50), (36, 54), (34, 76), (-4, 92), (2, 108), (48, 86), (52, 42), (22, 38), (20, 26), (60, 10)]]),
    "I": (34, [[(-4, 0), (34, -8), (30, 6), (22, 10), (24, 84), (36, 92), (-2, 106), (2, 92), (10, 88), (8, 12)]]),
}


def scrawl(size, at, high, rise, ink=(38, 38, 40)):
    """'CLASSIC' from `at`, its letters that high, climbing as it goes"""
    k = 8
    im = Image.new("L", (size[0] * k, size[1] * k), 0)
    d = ImageDraw.Draw(im)
    x = 0.0
    for i, c in enumerate("CLASSIC"):
        wide, lines = SCRAWL[c]
        tall = 1 + 0.10 * ((i * 5) % 3 - 1)
        for line in lines:
            P = [((at[0] + (x + px) * high / 100) * k, (at[1] - (x + px) * high / 100 * rise + (py * tall) * high / 100) * k) for px, py in line]
            d.line(P + P[:2], fill=255, width=9, joint="curve")
        x += wide + 9
    a = im.resize(size, Image.LANCZOS)
    out = Image.new("RGBA", size, ink + (0,))
    out.putalpha(a.point(lambda v: min(255, int(v * 1.15))))
    return out


def patches():
    main = [copy(268, 8, 62, 24, 206, 8, soft=1), copy(326, 8, 58, 24, 206, 8, soft=1), copy(348, 168, 38, 48, 386, 168, soft=1),
            paint(Image.new("RGBA", (16, 12), (22, 22, 22, 255)), 158, 98), paint(Image.new("RGBA", (14, 8), (22, 22, 22, 255)), 252, 208),
            paint(fitted(238, (214, 160, 48), 232, 22, ((232, 232, 230), 2), 0.95), 140, 3)]
    splash = [paint(fitted(236, None, 222, 2, ((120, 22, 20), 1)), 146, 110)]
    book = [copy(192, 130, 24, 50, 192, 186, 1, 0), copy(181, 130, 11, 13, 181, 186, 1, 0), copy(186, 170, 6, 10, 186, 186, 1, 0), copy(189, 142, 4, 4, 189, 186, 1, 0),
            paint(scrawl((150, 70), (21, 22), 26, 0.16), 66, 185)]
    gen = "ui/gen/%s.milo_ps2"
    return [(gen % "main", "mainmenu.tex", main), (gen % "splash", "splash_poster.tex", splash),
            (gen % "chooseprof", "notebook_cover.tex", book), (gen % "manage_band", "notebook_cover.tex", book)]


def main():
    HOME.mkdir(exist_ok=True)
    if "--logo" in sys.argv:
        logo()
    s = lambda t: struct.pack("<I", len(t)) + t.encode()
    L = patches()
    raw = struct.pack("<I", len(L)) + b"".join(s(a) + s(b) + struct.pack("<I", len(c)) + b"".join(c) for a, b, c in L)
    (HOME / "brand.bin").write_bytes(b"GHCB" + struct.pack("<I", len(raw)) + zlib.compress(raw, 9))
    print("brand.bin", len(raw), (HOME / "brand.bin").stat().st_size)


if __name__ == "__main__":
    main()
