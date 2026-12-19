"""Resolve Milo objects into a shared Xbox scene allocation."""

from dataclasses import dataclass, replace
from struct import unpack_from
import zlib

from xbox_geometry import Reader, VERTEX, geometry, read_mesh
from xbox_motion import hierarchy, motion, transform
from xbox_textures import bank, read_pass, read_tex, INTENSIFY


STORED, DEFLATED, SIZED = 0xCABEDEAF, 0xCBBEDEAF, 0xCDBEDEAF
MARK = b"\xad\xde\xad\xde"
REVISIONS = {
    10: {b"Tex": (8,), b"Mat": (21,), b"Mesh": (25,), b"View": (7,)},
    24: {b"Tex": (8, 10), b"Mat": (21, 27), b"Mesh": (25, 28),
         b"Group": (11, 12), b"Trans": (9,)},
    25: {kind: (rev,) for rev, kinds in (
        (0, b"CheckBox Set UIPicture UIProxy UITrigger"),
        (1, b"AnimFilter BandCharacter CharClipFilter CharClipGroup CharForeTwist "
            b"CharServoBone CharUpperTwist CharWalk CubeTex FxSendReverb MeshAnim "
            b"RandomGroupSeq Screenshot SerialGroupSeq UILabel"),
        (2, b"BandPlacer BandSlider CamAnim CharHair CharIKRod CharPosConstraint "
            b"LightAnim OutfitLoader ScreenMask WaitSeq"),
        (3, b"BandCrowdMeterDir BandScoreDisplay BandTextEntry CharBone CharDriverMidi "
            b"CharLookAt CharWeightSetter GHTrackDir ParticleSysAnim SfxSeq UIList Waypoint"),
        (4, b"BandStreakDisplay CharEyes CharIKMidi EnvAnim Flare TrackWidget"),
        (5, b"BandStarMeterDir CharDriver CharIKHand Environ FaceFxLipSyncServo Sfx SynthSample"),
        (6, b"TransAnim WorldCrowd"), (7, b"MatAnim"), (8, b"BandLeadMeter"),
        (9, b"Light LightPreset PostProc RndDir Trans"),
        (10, b"BandButton Character EventTrigger Tex"), (11, b"CharClipSamples"),
        (12, b"BandLabel Cam Group"), (15, b"Font"), (17, b"ObjectDir Text"),
        (25, b"Spotlight"), (27, b"CamShot"), (28, b"Mat Mesh"), (30, b"ParticleSys")
    ) for kind in kinds.split()}
}


def raw_directory(data):
    r = Reader(data)
    magic = r.word()
    if magic in REVISIONS:
        return data
    if magic not in (STORED, DEFLATED, SIZED):
        raise ValueError("unknown Milo container")
    first, count, largest = r.word(), r.word(), r.word()
    if not count or not 16 + count * 4 <= first <= len(data):
        raise ValueError("invalid Milo block table")
    blocks = Reader(data)
    blocks.at = first
    out = bytearray()
    for _ in range(count):
        block = blocks.take(r.word() & 0xffffff)
        if magic != STORED:
            limit = largest
            if magic == SIZED:
                limit = Reader(block).word()
                block = block[4:]
                if limit > largest:
                    raise ValueError("oversized Milo block")
            stream = zlib.decompressobj(-15)
            try:
                block = stream.decompress(block, limit + 1)
            except zlib.error as error:
                raise ValueError("corrupt Milo block") from error
            if (not stream.eof or stream.unused_data or len(block) > limit or
                    (magic == SIZED and len(block) != limit)):
                raise ValueError("invalid Milo block length")
        out.extend(block)
    return bytes(out)


@dataclass
class Directory:
    version: int
    root: tuple | None
    externals: tuple
    objects: dict


def directory(data):
    raw = raw_directory(data)
    r = Reader(raw)
    version = r.word()
    if version not in REVISIONS:
        raise ValueError("unknown Milo directory version")
    entries = []
    if version != 10:
        entries.append((r.string(), r.string()))
        r.take(8)  # hash table sizing hints
    entries.extend((r.string(), r.string()) for _ in range(r.word()))
    externals = r.names() if version == 10 else ()
    result = Directory(version, None, externals, {})
    for i, key in enumerate(entries):
        # Embedded bitmap and property data can also contain the delimiter.
        search = r.at
        while True:
            mark = raw.find(MARK, search)
            if mark < 0:
                raise ValueError(f"missing Milo boundary for {key!r}")
            search = mark + 4
            if i + 1 == len(entries):
                if search == len(raw):
                    break
            elif search + 4 <= len(raw):
                revision, = unpack_from("<I", raw, search)
                if revision in REVISIONS[version].get(entries[i + 1][0], range(256)):
                    break
        body = raw[r.at:mark]
        r.at = search
        if i == 0 and version != 10:
            result.root = (*key, body)
        elif key in result.objects:
            raise ValueError(f"duplicate Milo object {key!r}")
        else:
            result.objects[key] = body
    if r.at != len(raw):
        raise ValueError("trailing Milo data")
    return result


@dataclass(frozen=True)
class Node:
    local: tuple
    world: tuple
    constraint: int
    target: bytes
    preserve_scale: int
    parent: bytes


def node(body, version):
    r = Reader(body)
    if r.word() != 9:
        raise ValueError("expected Trans 9")
    r.object_header(version)
    return Node(VERTEX.unpack(r.take(48)), VERTEX.unpack(r.take(48)),
                r.word(), r.string(), r.take(1)[0], r.string())


class Textures(dict):
    def __init__(self, source, external, tables):
        super().__init__()
        self.source, self.external, self.tables = source, external, tables

    def __missing__(self, name):
        body = self.source.objects[b"Tex", name]
        self[name] = read_tex(body, self.source.version, self.external, self.tables)
        return self[name]


class Rig:
    def __init__(self, source, extra_nodes=None):
        self.source = source
        self.meshes = {}
        self.objects = dict(extra_nodes or {})
        legacy, parents = set(), {}
        for (kind, name), body in source.objects.items():
            if kind not in (b"Trans", b"Mesh"):
                continue
            if not name or name in self.objects:
                raise ValueError(f"ambiguous transform {name!r}")
            if kind == b"Trans":
                self.objects[name] = node(body, source.version)
                continue
            mesh = read_mesh(body, source.version)
            self.meshes[name] = self.objects[name] = mesh
            if unpack_from("<II", body) == (25, 8):
                legacy.add(name)
                for child in mesh.children:
                    if parents.setdefault(child, name) != name:
                        raise ValueError(f"multiple parents for {child!r}")
        for name in legacy:
            self.meshes[name] = self.objects[name] = replace(
                self.meshes[name], parent=parents.get(name, b""))
        self.nodes, self.parents, self.rest = hierarchy(self.objects)
        self.skins, self.bindings = {}, {}
        for name, mesh in self.meshes.items():
            if mesh.bone_data:
                r = Reader(mesh.bone_data)
                bones = [r.string() for _ in range(4)]
                matrices = [VERTEX.unpack(r.take(48)) for _ in range(4)]
                skin = tuple((self.nodes[b], m) if b else None for b, m in zip(bones, matrices))
                self.bindings[name] = self.skins.setdefault(skin, len(self.skins))

    def animation(self, name):
        return transform(self.source.objects[b"TransAnim", name], self.nodes, self.source.version)

    def banks(self, order, clips=(), plays=(), overrides=None, external=None, tables=None,
              templates=None, animated=()):
        """Use caller-resolved draw order and any specialized material passes."""
        textures = Textures(self.source, external, tables)
        passes, ids, chains = [], {}, {}
        order = tuple(order)
        templates = {role: tuple(names) for role, names in (templates or {}).items()}
        for draw in (order, *templates.values()):
            for name in draw:
                mesh = self.meshes[name]
                if not mesh.owner and not mesh.vertices and not mesh.indices:
                    continue
                material = mesh.material
                if material in chains:
                    continue
                chain, seen = [], set()
                current = material
                while current:
                    if current in seen:
                        raise ValueError("cyclic material passes")
                    seen.add(current)
                    if current not in ids:
                        first = len(passes)
                        if overrides and current in overrides:
                            passes.extend(overrides[current])
                            following = b""
                        else:
                            body = self.source.objects[b"Mat", current]
                            item, tail = read_pass(body, self.source.version, textures)
                            r = Reader(tail)
                            following = r.string()
                            intensify, cull = r.take(2)
                            r.take(20)  # emissive multiplier and specular parameters
                            maps = [r.string() for _ in range(5)]
                            per_pixel, normalize = r.take(2)
                            stencil = r.word() if self.source.version == 25 else 0
                            if r.at != len(tail) or any(maps) or per_pixel or stencil:
                                raise ValueError(f"specialized material required for {current!r}")
                            if intensify:
                                item = replace(item, flags=item.flags | INTENSIFY)
                            passes.append(item)
                        if first == len(passes):
                            raise ValueError("empty material override")
                        ids[current] = tuple(range(first, len(passes))), following
                    indices, current = ids[current]
                    chain.extend(indices)
                chains[material] = tuple(chain)
        geo, groups = geometry(self.meshes, order, self.nodes, chains, self.bindings, templates)
        tex, images = bank(passes, animated)
        anim = motion(self.parents, self.rest, self.skins, clips, plays)
        return Banks(geo, tex, anim, groups, images, chains)


@dataclass
class Banks:
    geometry: bytes
    textures: bytes
    motion: bytes
    groups: dict
    images: dict
    materials: dict
