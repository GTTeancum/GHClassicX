#!/usr/bin/env python3
"""The pictures of the multiplayer venue picker, as GH2's own kind of texture, in one file for the installer.

    tools/venue_photos.py <folder of <venue>.jpg> <out.bin>

Each photo is in it twice, large for the page and small for the strip of film, with the film itself and a soft
shadow, both drawn here. The photos are of the games' stages and stay out of git. Out: "GHCV", how many; then each
one's name's length, name, size and bytes; all but the first four bytes packed by zlib.
"""
import struct, sys, zlib
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter


def texture(image):  # 256 colours; 128 is solid; the PS2 keeps the palette's second and third eights of each 32 swapped
    image = image.convert("RGBA")
    if image.getextrema()[3][0] == 255:
        flat = image.convert("RGB").quantize(256, Image.Quantize.MEDIANCUT, kmeans=2, dither=Image.Dither.FLOYDSTEINBERG)
    else:
        flat = image.quantize(256, Image.Quantize.FASTOCTREE)
    colors = flat.getpalette("RGBA")
    colors += [0] * (1024 - len(colors))
    palette = bytearray(1024)
    for i in range(256):
        to = i ^ 24 if (i & 24) in (8, 16) else i
        r, g, b, a = colors[i * 4:i * 4 + 4]
        palette[to * 4:to * 4 + 4] = bytes((r, g, b, (a * 128 + 127) // 255))
    w, h = flat.size
    return struct.pack("<BBIBHHH19x", 1, 8, 3, 0, w, h, w) + palette + flat.tobytes()


def whole(image):  # every colour, for the large ones
    w, h = image.size
    return struct.pack("<BBIBHHH19x", 1, 24, 3, 0, w, h, w * 3) + image.convert("RGB").tobytes()


def film():  # one picture's length of it: black, with five holes down each side
    big = Image.new("RGB", (512, 640), (12, 10, 9))
    draw = ImageDraw.Draw(big)
    for i in range(5):
        for x in (14, 512 - 14 - 23):
            draw.rounded_rectangle((x, i * 128 + 32, x + 23, i * 128 + 95), 5, fill=(112, 109, 102))
    return big.resize((128, 128), Image.LANCZOS)


def shadow():
    alpha = Image.new("L", (64, 64), 0)
    ImageDraw.Draw(alpha).rectangle((8, 8, 55, 55), fill=255)
    out = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    out.putalpha(alpha.filter(ImageFilter.GaussianBlur(3.5)))
    return out


def main(folder, out):
    things = [("film", film()), ("shadow", shadow())]
    for photo in sorted(Path(folder).glob("*.jpg")):
        image = Image.open(photo).convert("RGB")
        w, h = image.size
        cut = round((w - h * 140 / 92) / 2)
        things.append((f"venue_{photo.stem}", image.resize((512, 256), Image.LANCZOS)))
        things.append((f"spot_{photo.stem}", image.crop((cut, 0, w - cut, h)).resize((128, 128), Image.LANCZOS)))
    body = struct.pack("<I", len(things))
    for name, image in things:
        name = f"ui/image/gen/ghc_{name}.png_ps2"
        data = (whole if "/ghc_venue_" in name else texture)(image)
        body += struct.pack("<I", len(name)) + name.encode() + struct.pack("<I", len(data)) + data
    Path(out).write_bytes(b"GHCV" + struct.pack("<I", len(body)) + zlib.compress(body, 9))
    print(len(things), "pictures,", len(body) >> 10, "KB")


if __name__ == "__main__":
    main(*sys.argv[1:])
