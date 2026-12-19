"""Offline Harmonix bitmap conversion and scene-local NV2A material banks."""

from dataclasses import dataclass
from math import isfinite
from struct import Struct, unpack_from, pack_into, iter_unpack
from zlib import crc32

from xbox_geometry import Reader


HEADER = Struct("<4s7I")
IMAGE = Struct("<8I")
PASS = Struct("<4I10fI12f")
UV, PROJECTED, REFLECTED = range(3)
LIMIT = 10 * 1024 * 1024
NONE = 0xffffffff
ARGB, DXT1, DXT5 = 6, 12, 15
WRAP, NEAREST, CUT, WRITE_ALPHA, TEST_DEST, DECAL = 1, 2, 4, 8, 16, 32
PRELIT, VERT_DYN, ENVIRON, INTENSIFY, HIGHLIGHT, CUT_HALF = 64, 128, 256, 512, 1024, 2048


def extent(n):
    if not 1 <= n <= 4096:
        raise ValueError("invalid image dimension")
    return 1 << (n - 1).bit_length()


def offsets(size, other, vertical):
    # Interleave until the short axis runs out of bits.
    result = [0]
    bit = 1
    while bit < size:
        shift = (bit.bit_length() - 1) + min(bit.bit_length() - 1 + vertical,
                                              other.bit_length() - 1)
        result += [v | (1 << shift) for v in result]
        bit *= 2
    return result


def swizzle(bgra, w, h, width, height):
    if len(bgra) != w * h * 4:
        raise ValueError("invalid BGRA plane size")
    xs = offsets(width, height, 0)
    ys = offsets(height, width, 1)
    out = bytearray(width * height * 4)
    for y, row in enumerate(ys):
        base = min(y, h - 1) * w
        for x, col in enumerate(xs):
            src = (base + min(x, w - 1)) * 4
            dst = (row | col) * 4
            out[dst:dst + 4] = bgra[src:src + 4]
    return out


def pixel_offset(x, y, w, h, pitch, bits, tables):
    if tables is None:
        return y * pitch + x * bits // 8, x & 1
    quad = (y >> 2) & 3
    table = tables[quad & 1]
    if bits == 8:
        t = table[(y & 3) * 16 + (x & 15)]
        base = (y >> 2) * 4 * pitch + (x >> 4) * 32
        return base + t + (2 * pitch - 32 if t >= 32 else 0), 0
    if w > 128 and h > 128:
        stripe = (w >> 7) * 256 + ((h * 2) & 224)
        row = (y >> 7) * 32 + ((x & 127) >> 5) * 8 + quad * 2
        col = ((x >> 7) + ((y & 127) >> 4)) * 256
    else:
        stripe, row, col = h * 2, (x >> 5) * 8 + quad * 2, (y >> 4) * 32
    entry = table[(y & 3) * 32 + (x & 31)]
    t = entry >> 1
    return row * stripe + col + t + (stripe - 32 if t >= 32 else 0), entry & 1


def ps2_plane(data, palette, w, h, pitch, bits, order, tables):
    if pitch < (w * bits + 7) // 8 or len(data) != pitch * h:
        raise ValueError("invalid bitmap pitch")
    if not (order & 4 and bits in (4, 8)):
        tables = None
    elif not tables or len(tables) != 2 or any(len(t) != 512 // bits for t in tables):
        raise ValueError("missing PixelOffset tables for this release")
    out = bytearray()
    for y in range(h):
        for x in range(w):
            pos, high = pixel_offset(x, y, w, h, pitch, bits, tables)
            if not 0 <= pos < len(data):
                raise ValueError("pixel outside level")
            if bits <= 8:
                index = data[pos] if bits == 8 else (data[pos] >> (4 * high)) & 15
                if bits == 8 and order & 2 and (index & 24) in (8, 16):
                    index ^= 24
                b, g, r, a = palette[index * 4:index * 4 + 4]
            elif bits == 16:
                v, = unpack_from("<H", data, pos)
                b, g, r, a = (v & 31) << 3, (v >> 2) & 248, (v >> 7) & 248, 255 * (v >> 15)
            else:
                b, g, r = data[pos:pos + 3]
                a = data[pos + 3] if bits == 32 else 255
            if order & 1:
                b, r = r, b
            if order & 2:
                a = min(255, a * 255 >> 7)
            out.extend((b, g, r, a))
    return out


def alpha_block(data):
    a, b = data[:2]
    n = 7 if a > b else 5
    values = [a, b] + [((n - i) * a + i * b + n // 2) // n for i in range(1, n)]
    if n == 5:
        values.extend((0, 255))
    indices = int.from_bytes(data[2:8], "little")
    return [values[(indices >> (3 * i)) & 7] for i in range(16)]


def decode_blocks(data, w, h, encoding):
    size = 8 if encoding == 8 else 16
    out = bytearray(w * h * 4)
    for start in range(0, len(data), size):
        block = data[start:start + size]
        by, bx = divmod(start // size, (w + 3) // 4)
        if encoding == 32:
            green, red = alpha_block(block), alpha_block(block[8:])
            pixels = [(255, g, r, 255) for g, r in zip(green, red)]
        else:
            a, b, idx = unpack_from("<HHI", block, size - 8)
            colors = []
            for v in (a, b):
                blue, green, red = v & 31, (v >> 5) & 63, v >> 11
                colors.append((blue * 8 + (blue >> 2), green * 4 + (green >> 4),
                               red * 8 + (red >> 2)))
            pairs = list(zip(*colors))
            if encoding == 24 or a > b:
                colors.extend(tuple(((3 - i) * x + i * y + 1) // 3 for x, y in pairs)
                              for i in (1, 2))
            else:
                colors.extend((tuple((x + y) // 2 for x, y in pairs), (0, 0, 0)))
            alpha = alpha_block(block) if encoding == 24 else [255] * 16
            pixels = [(*colors[(idx >> (2 * i)) & 3], alpha[i]) for i in range(16)]
        for i, pixel in enumerate(pixels):
            x, y = bx * 4 + i % 4, by * 4 + i // 4
            if x < w and y < h:
                at = 4 * (y * w + x)
                out[at:at + 4] = bytes(pixel)
    return out


@dataclass(frozen=True)
class Texture:
    width: int
    height: int
    levels: int
    format: int
    data: bytes


def bitmap(body: bytes, tables=None):
    """Read one revision 1 bitmap. Return the texture and bytes consumed."""
    if len(body) < 32 or body[0] != 1:
        raise ValueError("unsupported bitmap header")
    bits, order, mips, w, h, pitch = unpack_from("<BIBHHH", body, 1)
    width, height = extent(w), extent(h)
    if mips >= max(w, h).bit_length():
        raise ValueError("extra mip levels")
    at = 32
    planes = []
    if order in (8, 24, 32):
        direct = (w, h) == (width, height) and min(w, h) >> mips >= 4 and order != 32
        for level in range(mips + 1):
            x, y = max(1, w >> level), max(1, h >> level)
            size = ((x + 3) // 4) * ((y + 3) // 4) * (8 if order == 8 else 16)
            if at + size > len(body):
                raise ValueError("short compressed mip")
            block = bytearray(body[at:at + size])
            block[::2], block[1::2] = block[1::2], block[::2]
            at += size
            # Harmonix BC1 treats selector 3 as opaque black in three-color mode.
            if direct and order == 8:
                direct = not any(a <= b and (idx & (idx >> 1) & 0x55555555)
                                 for a, b, idx in iter_unpack("<HHI", block))
            planes.append((x, y, block))
        if direct:
            return Texture(w, h, mips + 1, DXT1 if order == 8 else DXT5,
                           b"".join(p for _, _, p in planes)), at
        planes = [(x, y, decode_blocks(p, x, y, order)) for x, y, p in planes]
    else:
        if order > 7 or bits not in (4, 8, 16, 24, 32):
            raise ValueError("unsupported bitmap encoding")
        size = (4 << bits) if bits <= 8 else 0
        palette = body[at:at + size]
        at += size
        for level in range(mips + 1):
            x, y = max(1, w >> level), max(1, h >> level)
            row = max((x * bits + 7) // 8, pitch >> level)
            if not level and row != pitch:
                raise ValueError("short base pitch")
            data = body[at:at + row * y]
            at += row * y
            planes.append((x, y, ps2_plane(data, palette, x, y, row, bits, order, tables)))
    raw = b"".join(swizzle(p, x, y, max(1, width >> i), max(1, height >> i))
                   for i, (x, y, p) in enumerate(planes))
    return Texture(w, h, len(planes), ARGB, raw), at


@dataclass(frozen=True)
class Material:
    texture: Texture | None = None
    blend: int = 1
    depth: int = 1
    flags: int = 0
    color: tuple = (1., 1., 1., 1.)
    uv: tuple = (1., 0., 0., 1., 0., 0.)
    texgen: int = UV
    coordinates: tuple = (0.,) * 12


def read_tex(body, version, external=None, tables=None):
    """Resolve embedded Tex 8/10 data or an archive-relative bitmap reference.

    The resolver receives an opaque source name, never a destination path.
    """
    r = Reader(body)
    revision = r.word()
    if revision == 10:
        r.object_header(version)
    elif revision != 8:
        raise ValueError(f"unsupported Tex revision {revision}")
    width, height, _ = r.word(), r.word(), r.word()
    source = r.string()
    r.word()
    kind = r.word()
    r.take(1)
    if kind & 10:
        raise ValueError("render target requires live surface binding")
    payload = body[r.at:]
    if not payload:
        if not external or not source:
            raise ValueError("missing texture source")
        payload = external(source)
    texture, used = bitmap(payload, tables)
    if (texture.width, texture.height) != (width, height) or used != len(payload):
        raise ValueError("texture extent mismatch")
    return texture


def uv_transform(mode, matrix):
    if not mode:
        return (1., 0., 0., 1., 0., 0.)
    if mode not in (1, 4):
        raise ValueError(f"texgen {mode} requires per-view coordinates")
    a, b, c, d = matrix[0], -matrix[1], -matrix[3], matrix[4]
    x, y = matrix[9:11]
    if mode == 1:
        x, y = -x - 0.5, y - 0.5
        x, y = x * a + y * c + 0.5, x * b + y * d + 0.5
    return a, b, c, d, x, y


def texture_coordinates(mode, matrix):
    """Precompute world-space columns for the NV2A dot products."""
    if mode not in (3, 5):
        return uv_transform(mode, matrix), UV, (0.,) * 12
    if len(matrix) != 12 or not all(map(isfinite, matrix)):
        raise ValueError("invalid texture basis")
    columns = []
    # Milo's texture axes are X, -Z, Y. Projection uses FastInvert,
    # reflection transposes the rotation without the inverse scale.
    for axis, sign in ((0, 1), (2, -1), (1, 1)):
        row = matrix[axis * 3:axis * 3 + 3]
        offset = 0.
        if mode == 3:
            length2 = sum(x*x for x in row)
            if not length2:
                raise ValueError("singular projector axis")
            sign /= length2
            offset = -sign * sum(x*y for x, y in zip(row, matrix[9:]))
        columns.extend(sign*x for x in row)
        columns.append(offset)
    return uv_transform(0, matrix), PROJECTED if mode == 3 else REFLECTED, tuple(columns)


def read_pass(body, version, textures):
    """Read the common diffuse pass and return its revision-specific tail."""
    r = Reader(body)
    if r.word() != (28 if version == 25 else 27):
        raise ValueError("expected a Mat 27/28 diffuse pass")
    r.object_header(version)
    blend = r.word()
    color = unpack_from("<4f", r.take(16))
    prelit, environ = r.take(2)
    depth = r.word()
    cut, write = r.take(2)
    mode, wrap = r.word(), r.word()
    matrix = unpack_from("<12f", r.take(48))
    diffuse = r.string()
    texture = textures[diffuse] if diffuse and blend else None
    flags = ((PRELIT if prelit else 0) | (ENVIRON if environ else 0) |
             (CUT if cut else 0) | (WRITE_ALPHA if write else 0) | (WRAP if wrap else 0))
    if texture and blend == 2 and not prelit:
        flags |= HIGHLIGHT
    uv, texgen, coordinates = texture_coordinates(mode if texture else 0, matrix)
    return Material(texture, blend if blend < 6 else 3, depth if depth < 5 else 1,
                    flags, color, uv, texgen, coordinates), body[r.at:]


def read_mat21(body):
    """Keep GH1's ordered stage records, texture names and shared lighting tail."""
    r = Reader(body)
    if r.word() != 21:
        raise ValueError("expected a GH1 Mat 21")
    stages = tuple((r.take(60), r.string()) for _ in range(r.word()))
    blend, color = r.word(), unpack_from("<4f", r.take(16))
    if len(body) - r.at < 6:
        raise ValueError("truncated GH1 material")
    return stages, blend, color, body[r.at:-6], body[-6], body[-5:]


def bank(passes, animated=()):
    """Return GXT2 and texture IDs for the animation compiler.

    Deduplicate across static passes and all keyed texture frames. Pass order
    defines material IDs even when two materials start with identical state.
    """
    textures = {}
    records = bytearray()
    for m in passes:
        if not (0 <= m.blend < 6 and 0 <= m.depth < 5 and 0 <= m.flags < 4096):
            raise ValueError("invalid pass state")
        if (len(m.color) != 4 or len(m.uv) != 6 or len(m.coordinates) != 12 or
                m.texgen not in (UV, PROJECTED, REFLECTED) or
                not all(map(isfinite, m.color + m.uv + m.coordinates))):
            raise ValueError("invalid material constants")
        image = NONE
        if m.texture is not None:
            t = m.texture
            if m.flags & WRAP and (extent(t.width), extent(t.height)) != (t.width, t.height):
                raise ValueError("padded texture cannot repeat at the allocation boundary")
            image = textures.setdefault(t, len(textures))
        records.extend(PASS.pack(image, m.blend, m.depth, m.flags, *m.color, *m.uv,
                                 m.texgen, *m.coordinates))
    for texture in animated:
        textures.setdefault(texture, len(textures))
    if not records:
        raise ValueError("empty material bank")
    table = HEADER.size + len(textures) * IMAGE.size
    out = bytearray(table) + records
    for t, i in textures.items():
        out.extend(bytes(-len(out) % 128))
        IMAGE.pack_into(out, HEADER.size + i * IMAGE.size, len(out), len(t.data), t.width,
                        t.height, extent(t.width), extent(t.height), t.levels, t.format)
        out.extend(t.data)
    if len(out) > LIMIT:
        raise ValueError("texture bank exceeds scene budget")
    HEADER.pack_into(out, 0, b"GXT2", len(out), len(textures), len(records) // PASS.size,
                     table, IMAGE.size, PASS.size, 0)
    pack_into("<I", out, 28, crc32(out))
    return bytes(out), textures
