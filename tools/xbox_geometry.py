"""Convert Milo mesh bodies into shared NV2A vertex and index ranges."""

from dataclasses import dataclass
from math import isfinite
from struct import Struct, pack_into, unpack_from, iter_unpack
from zlib import crc32


HEADER = Struct("<4s8I")
ENVIRONMENT = Struct("<3f4I10f")
RANGE = Struct("<4I6f")
DRAW = Struct("<5I")
SPAN = Struct("<4I")
VERTEX = Struct("<12f")
LIMIT = 6 * 1024 * 1024


class Reader:
    def __init__(self, body):
        self.body = body
        self.at = 0

    def take(self, size):
        start = self.at
        self.at += size
        if self.at > len(self.body):
            raise ValueError("truncated Milo object")
        return self.body[start:self.at]

    def word(self):
        return int.from_bytes(self.take(4), "little")

    def string(self):
        return self.take(self.word())

    def names(self):
        return tuple(self.string() for _ in range(self.word()))

    def object_header(self, version):
        if self.word() != int(version == 25):
            raise ValueError("unexpected object header")
        self.string()
        if self.take(1)[0]:
            self.array()
        if version == 25:
            self.string()  # 360 authoring note

    def array(self, depth=0):
        if depth >= 64:
            raise ValueError("excessive mesh property nesting")
        for _ in range(unpack_from("<H", self.take(6))[0]):
            kind = self.word()
            if kind in (16, 17, 19):
                self.array(depth + 1)
            elif kind in (0, 1):
                self.take(4)
            elif kind in (4, 5, 18):
                self.string()
            else:
                raise ValueError(f"unknown property node {kind}")


@dataclass(frozen=True)
class Mesh:
    local: tuple
    world: tuple
    children: tuple
    constraint: int
    target: bytes
    preserve_scale: int
    parent: bytes
    showing: bool
    draws: tuple
    draw_order: float
    material: bytes
    owner: bytes
    vertices: bytes
    indices: bytes
    bone_data: bytes


def read_mesh(body: bytes, version=24) -> Mesh:
    """Read Mesh 25/28. Keep object references in their original byte encoding."""
    r = Reader(body)
    rev = r.word()
    if rev == 28:
        r.object_header(version)
    elif rev != 25:
        raise ValueError(f"unsupported mesh revision {rev}")
    trans = r.word()
    if trans not in (8, 9):
        raise ValueError(f"unsupported transform revision {trans}")
    local, world = VERTEX.unpack(r.take(48)), VERTEX.unpack(r.take(48))
    if not all(map(isfinite, local + world)):
        raise ValueError("invalid mesh transform")
    children = r.names() if trans == 8 else ()
    constraint, target, scale, parent = r.word(), r.string(), r.take(1)[0], r.string()
    draw = r.word()
    if draw not in (1, 3):
        raise ValueError(f"unsupported draw revision {draw}")
    showing = bool(r.take(1)[0])
    draws = r.names() if draw == 1 else ()
    r.take(16)  # recompute bounds from the actual geometry
    draw_order = unpack_from("<f", r.take(4))[0] if draw == 3 else 0.0
    if not isfinite(draw_order):
        raise ValueError("invalid draw order")
    material, owner = r.string(), r.string()
    r.take(8)
    if r.take(1)[0]:
        raise ValueError("BSP mesh requires tree decoding")
    vertices = bytearray(r.take(r.word() * VERTEX.size))
    # Match render/scene.h vuFloat for VU exponents that IEEE reserves
    # for infinities/NaNs. A venue normal can legitimately use these.
    for i, (bits,) in enumerate(iter_unpack("<I", vertices)):
        if (bits & 0x7f800000) == 0x7f800000:
            pack_into("<I", vertices, i * 4, (bits & 0x807fffff) | (227 << 23))
    faces = r.word()
    indices = r.take(faces * 6)
    groups = r.take(r.word())
    if groups and (faces or not owner) and sum(groups) != faces:
        raise ValueError("invalid face groups")
    # A null bone reference precedes the optional strip cache. The Xbox
    # uses the original faces. Preserve nonempty bindings for rig resolution.
    bone_data = body[r.at:]
    if len(bone_data) < 4:
        raise ValueError("missing bone reference")
    if not unpack_from("<I", bone_data)[0]:
        bone_data = b""
    return Mesh(local, world, children, constraint, target, scale, parent,
                showing, draws, draw_order, material, owner, bytes(vertices), indices, bone_data)


def bounds(vertices, indices):
    count = len(vertices) // VERTEX.size
    if not 0 < count <= 65536 or not indices or len(indices) % 6:
        raise ValueError("invalid triangle list")
    if any(i >= count for i, in iter_unpack("<H", indices)):
        raise ValueError("face outside vertex range")
    lo, hi = [float("inf")] * 3, [-float("inf")] * 3
    for v in VERTEX.iter_unpack(vertices):
        if not all(map(isfinite, v)):
            raise ValueError("nonfinite vertex")
        for axis in range(3):
            lo[axis] = min(lo[axis], v[axis])
            hi[axis] = max(hi[axis], v[axis])
    return lo + hi


@dataclass(frozen=True)
class Light:
    node: bytes
    kind: int
    color: tuple
    radius: float = 0.


@dataclass(frozen=True)
class Lighting:
    ambient: tuple
    lights: tuple

    def encode(self, nodes):
        # PsEnviron selects the first point anywhere in the list, otherwise
        # the first three directional lights. Transforms stay animation-driven.
        point = next((light for light in self.lights if light.kind == 0), None)
        chosen = [point] if point else [light for light in self.lights if light.kind == 1][:3]
        radius = point.radius if point else 0.
        if (len(self.ambient) != 3 or not all(map(isfinite, self.ambient)) or
                (point and (not isfinite(radius) or radius <= 0))):
            raise ValueError("invalid environment")
        indices, colors = [0] * 3, [0.] * 9
        for i, light in enumerate(chosen):
            if len(light.color) != 3 or not all(map(isfinite, light.color)):
                raise ValueError("invalid light color")
            indices[i] = nodes[light.node]
            colors[i*3:i*3+3] = light.color
        return ENVIRONMENT.pack(*self.ambient, 4 if point else len(chosen), *indices, *colors, radius)


def geometry(meshes, order, nodes, materials, skins, templates=None, spans=(), environments=None):
    """Compile a directory using resolved zero-based node/material/skin IDs.

    order comes from the authored draw hierarchy and may repeat objects.
    Bone palettes belong to instances, independent of shared vertex storage.
    """
    unique, ranges, draws = {}, [], []
    def append(name, template=False):
        mesh = owner = meshes[name]
        seen = {name}
        key = name
        while owner.owner and owner.owner != key:
            key = owner.owner
            if key in seen:
                raise ValueError("cyclic geometry owner")
            seen.add(key)
            owner = meshes[key]
        if not owner.indices and not owner.vertices:
            return  # transform-only node
        data = owner.vertices, owner.indices
        if data not in unique:
            unique[data] = len(ranges)
            ranges.append((*data, bounds(*data)))
        skin = skins[name] + 1 if mesh.bone_data else 0
        if mesh.bone_data and skin <= 0:
            raise ValueError("unresolved skin")
        passes = materials[mesh.material]
        if isinstance(passes, int):
            passes = (passes,)
        if not passes:
            raise ValueError("empty material pass list")
        for material in passes:
            draws.append((unique[data], nodes[name], material, skin, 2 if template else mesh.showing))
    offsets, lighting = [], {}
    for name in order:
        offsets.append(len(draws))
        if environments and name in environments:
            encoded = environments[name].encode(nodes)
            draws.append((lighting.setdefault(encoded, len(lighting)), nodes[name], 0, 0, 3))
        else:
            append(name)
    offsets.append(len(draws))
    visibility = []
    for start, end, node, showing in spans:
        if not 0 <= start < end < len(offsets):
            raise ValueError("invalid draw span")
        if offsets[start] != offsets[end]:
            visibility.append((offsets[start], offsets[end], nodes[node], showing))
    visibility.sort(key=lambda item: (item[0], -item[1]))
    groups = {}
    if templates is not None:
        for role, names in templates.items():
            first = len(draws)
            for name in names:
                append(name, True)
            if len(draws) == first or any(d[3] for d in draws[first:]):
                raise ValueError("empty or skinned rigid template")
            groups[role] = (first, len(draws) - first)
    if not ranges:
        raise ValueError("empty scene")
    light_at = HEADER.size + len(ranges) * RANGE.size
    span_at = light_at + len(lighting) * ENVIRONMENT.size
    draw_at = span_at + len(visibility) * SPAN.size
    raw = bytearray(draw_at + len(draws) * DRAW.size)
    raw[light_at:span_at] = b"".join(lighting)
    for i, span in enumerate(visibility):
        SPAN.pack_into(raw, span_at + i * SPAN.size, *span)
    for i, draw in enumerate(draws):
        DRAW.pack_into(raw, draw_at + i * DRAW.size, *draw)
    for i, (vertices, indices, box) in enumerate(ranges):
        raw.extend(bytes(-len(raw) % 64))
        start = len(raw)
        raw.extend(vertices)
        index_at = len(raw)
        raw.extend(indices)
        RANGE.pack_into(raw, HEADER.size + i * RANGE.size, start, len(vertices) // 48,
                        index_at, len(indices) // 2, *box)
        if len(raw) > LIMIT:
            raise ValueError("scene exceeds resident geometry budget")
    HEADER.pack_into(raw, 0, b"GXG3", len(raw), len(ranges), len(draws),
                     draw_at, VERTEX.size, RANGE.size, 0, len(lighting))
    pack_into("<I", raw, 28, crc32(raw))
    return bytes(raw) if templates is None else (bytes(raw), groups)
