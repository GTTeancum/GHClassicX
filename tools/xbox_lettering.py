"""Compile resolved Milo bitmap font metrics for Xbox label layout."""

from dataclasses import dataclass
from math import isfinite
from struct import Struct, pack, pack_into, unpack_from
from zlib import crc32

from xbox_geometry import Reader
from xbox_textures import PRELIT


HEADER = Struct("<4s5I2f")
GLYPH = Struct("<I4f")


def typeface(glyphs, du, dv, pairs, fallback):
    """Keys are Unicode scalars, widths, advances and pair offsets use cell units."""
    codes = sorted(glyphs)
    if (not 0 < len(codes) <= 65535 or fallback not in glyphs or
            not (0 < du <= 1 and 0 < dv <= 1)):
        raise ValueError("invalid font metrics")
    index = {code: i for i, code in enumerate(codes)}
    raw = bytearray(HEADER.size)
    for code in codes:
        u, v, width, advance = glyphs[code]
        if (not 0 <= code <= 0x10ffff or 0xd800 <= code <= 0xdfff or
                not all(map(isfinite, (u, v, width, advance))) or
                min(u, v, width, advance) < 0 or u + du * width > 1.0001 or v + dv > 1.0001):
            raise ValueError(f"invalid glyph U+{code:04X}")
        raw.extend(GLYPH.pack(code, u, v, width, advance))
    for (left, right), adjust in sorted(pairs.items()):
        if left not in index or right not in index or not isfinite(adjust):
            raise ValueError("unresolved kerning pair")
        raw.extend(pack("<If", index[left] << 16 | index[right], adjust))
    HEADER.pack_into(raw, 0, b"GXF1", len(raw), 0, len(codes), len(pairs), index[fallback], du, dv)
    pack_into("<I", raw, 8, crc32(raw))
    return bytes(raw)


def font15(body, codepoints, fallback, decode_pairs=None):
    """Read Font revision 15 after sheet resolution and glyph repair.

    The locale supplies the byte-to-Unicode map. Preserve the source's
    kerning records for the game-specific decoder when present.
    """
    r = Reader(body)
    revision, obj = r.word(), r.word()
    if revision != 15 or obj not in (0, 1):
        raise ValueError("unsupported Milo font revision")
    r.string()
    if r.take(1)[0]:
        r.array()
    if obj:
        r.string()
    material = r.string()
    cell_x, cell_y, size, tracking = unpack_from("<4f", r.take(16))
    chars = r.string()
    pairs = {}
    if r.take(1)[0]:
        records = r.take(8 * r.word())
        if records:
            if decode_pairs is None:
                raise ValueError("unresolved font kerning")
            pairs = decode_pairs(records, codepoints)
    owner = r.string()
    mono, packed, w, h, du, dv = unpack_from("<BBIIff", r.take(18))
    if (not w or not h or packed > 1 or mono > 1 or not all(map(isfinite, (cell_x, cell_y, size, tracking)))
            or min(cell_x, cell_y) <= 0):
        raise ValueError("invalid font sheet")
    table = r.take(256 * 16)
    if r.at != len(body):
        raise ValueError("trailing font data")
    glyphs = {}
    for byte in set(chars):
        code = codepoints[byte]
        if code in glyphs:
            raise ValueError("ambiguous font mapping")
        glyphs[code] = unpack_from("<4f", table, byte * 16)
    metrics = typeface(glyphs, du, dv, pairs, fallback)
    return dict(metrics=metrics, material=material, owner=owner, pixels=(w, h),
                cell=(cell_x, cell_y), size=size, tracking=tracking, monospace=bool(mono))


@dataclass(frozen=True)
class Caption:
    face: int
    node: int
    material: int
    align: int
    x: float
    z: float
    width: float
    height: float
    tracking: float
    max_width: float
    color: tuple

    def encode(self):
        values = self.x, self.z, self.width, self.height, self.tracking, self.max_width, *self.color
        if (self.align not in (0, 1, 2) or not all(map(isfinite, values)) or
                min(self.width, self.height) <= 0 or self.max_width < 0 or
                len(self.color) != 4 or any(not 0 <= c <= 1 for c in self.color)):
            raise ValueError("invalid caption style")
        return pack("<4I10f", self.face, self.node, self.material, self.align, *values)


def menu_fields(fields, materials, font_count, node_count):
    kinds = ("input", "band", "profile", "title", "artist", "score", "stars", "streak", "percent",
             "offer_title", "offer_artist", "price", "wallet", "offer_number", "offer_count",
             "shop_band")
    if not 1 <= len(fields) <= 128:
        raise ValueError("invalid menu label count")
    raw = bytearray(pack("<4sIII", b"GXD1", 16 + 64 * len(fields), 0, len(fields)))
    for name, index, caption in fields:
        kind = kinds.index(name)
        if (not 0 <= caption.face < font_count or not 0 <= caption.node < node_count or
                not 0 <= caption.material < len(materials) or
                materials[caption.material].texture is None or not materials[caption.material].flags & PRELIT or
                (5 <= kind <= 8 and index not in (0, 1)) or (kind >= 9 and index != 0) or
                (kind == 1 and index not in range(8)) or
                (kind == 2 and index not in range(1, 8))):
            raise ValueError("invalid menu label reference")
        raw.extend(pack("<II", kind, index))
        raw.extend(caption.encode())
    pack_into("<I", raw, 8, crc32(raw))
    return bytes(raw)


def paper(game, frame_samples, row_height, visible, controls, header, title, focused,
          artist, store, extras, materials, font_count, node_count):
    """frame_samples maps authored sel_song.view frame numbers to GXM2 clock positions."""
    above, below = visible
    accept, back, previous, following = controls
    if (not header or not title or not focused or not isfinite(row_height) or row_height <= 0
            or not all(controls) or
            any(a & b for i, a in enumerate(controls) for b in controls[i+1:])):
        raise ValueError("invalid paper dimensions or navigation")
    start = int(game == "gh1")
    samples = [frame_samples[i + start] for i in range(64)]
    raw = bytearray(pack("<4sIIIf6H64I", b"GXP1", 0, 0, int(artist is not None),
                         row_height, above, below, accept, back, previous, following, *samples))
    for caption in (header, title, focused, artist):
        if caption is not None:
            if not (0 <= caption.node < node_count and 0 <= caption.face < font_count and
                    0 <= caption.material < len(materials)):
                raise ValueError("unresolved caption reference")
            material = materials[caption.material]
            if material.texture is None or not material.flags & PRELIT:
                raise ValueError("caption requires a textured prelit material")
        raw.extend(caption.encode() if caption is not None else bytes(56))
    if not store or not extras or "\0" in store + extras:
        raise ValueError("invalid paper headings")
    a = store.encode("utf-8") + b"\0"
    raw.extend(pack("<II", len(raw) + 8, len(raw) + 8 + len(a)))
    raw.extend(a + extras.encode("utf-8") + b"\0")
    pack_into("<I", raw, 4, len(raw))
    pack_into("<I", raw, 8, crc32(raw))
    return bytes(raw)
