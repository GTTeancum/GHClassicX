"""Resolve Milo objects into a shared Xbox scene allocation."""

from bisect import bisect_left, bisect_right
from dataclasses import dataclass, replace
from math import hypot, isfinite
from struct import iter_unpack, unpack_from
import zlib

from xbox_geometry import Light, Lighting, Reader, VERTEX, geometry, read_mesh
from xbox_motion import (hierarchy, motion, transform, MaterialKeys, TEXTURE, UV_KEYS, NONE,
                         UV_CENTER, UV_ROTATE_CENTER, UV_ROTATE_ORIGIN,
                         FrameFilter, Play, legacy_clock)
from xbox_textures import bank, read_pass, read_tex, uv_transform, extent, INTENSIFY, WRAP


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
    return read_node(r, False)[0]


def read_node(r, legacy):
    local, world = VERTEX.unpack(r.take(48)), VERTEX.unpack(r.take(48))
    children = r.names() if legacy else ()
    return Node(local, world, r.word(), r.string(), r.take(1)[0], r.string()), children


@dataclass(frozen=True)
class Group:
    children: tuple
    showing: bool
    draws: tuple
    draw_order: float
    owner: bytes
    tail: bytes


def environment(body):
    r = Reader(body)
    if r.word() != 1 or r.word() != 1:
        raise ValueError("expected Environ 1 with Draw 1")
    showing, draws = bool(r.take(1)[0]), r.names()
    r.take(16)
    return Group((), showing, draws, 0., b"", body[r.at:])


def light_node(name, body, version):
    r = Reader(body)
    revision = r.word()
    if version == 10:
        if r.word() != 8:
            raise ValueError("expected Light Trans 8")
        obj, children = read_node(r, True)
        # Preserve the revision-specific tail for the section's light resolver.
        return obj, children, body[r.at:]
    if revision not in (6, 9):
        raise ValueError("unsupported Light revision")
    r.object_header(version)
    if r.word() != 9:
        raise ValueError("expected Light Trans 9")
    obj, children = read_node(r, False)
    color = unpack_from("<4f", r.take(16))
    radius, kind = unpack_from("<fI", r.take(8))
    r.take(2)
    if revision == 9:
        r.take(16)
        r.string()
        r.string()
    if r.at != len(body):
        raise ValueError("unexpected Light fields")
    return obj, children, Light(name, kind, color[:3], radius)


def group(body, version):
    r = Reader(body)
    revision = r.word()
    if revision == 7:
        legacy_clock(r)  # animation children are independent of the draw list
        if r.word() != 8:
            raise ValueError("expected View Trans 8")
        transform_node, children = read_node(r, True)
        if r.word() != 1:
            raise ValueError("expected View Draw 1")
        showing, draws = bool(r.take(1)[0]), r.names()
        r.take(16)
        owner = r.string() if r.at < len(body) else b""
        order = 0.0
    elif revision == 12:
        r.object_header(version)
        if r.word() != 4:
            raise ValueError("expected Group Anim 4")
        r.take(8)
        if r.word() != 9:
            raise ValueError("expected Group Trans 9")
        transform_node, children = read_node(r, False)
        if r.word() != 3:
            raise ValueError("expected Group Draw 3")
        showing = bool(r.take(1)[0])
        r.take(16)
        order, = unpack_from("<f", r.take(4))
        if not isfinite(order):
            raise ValueError("invalid Group order")
        draws, owner = r.names(), b""
    else:
        raise ValueError(f"unsupported Group revision {revision}")
    return transform_node, Group(children, showing, draws, order, owner, body[r.at:])


class Textures(dict):
    def __init__(self, source, external, tables):
        super().__init__()
        self.source, self.external, self.tables = source, external, tables

    def __missing__(self, name):
        body = self.source.objects[b"Tex", name]
        self[name] = read_tex(body, self.source.version, self.external, self.tables)
        return self[name]


class VectorKeys:
    """Piecewise linear source curve, including coincident step keys."""

    def __init__(self, data):
        self.keys = tuple(iter_unpack("<4f", data))
        self.times = tuple(k[3] for k in self.keys)
        if (any(not all(map(isfinite, k)) for k in self.keys) or
                any(a > b for a, b in zip(self.times, self.times[1:]))):
            raise ValueError("invalid MatAnim vector curve")

    def at(self, frame, occurrence, default):
        if not self.keys:
            return default
        i = bisect_left(self.times, frame)
        if i == len(self.keys):
            return self.keys[-1][:3]
        if self.times[i] == frame:
            end = bisect_right(self.times, frame, i)
            return self.keys[min(i + occurrence, end - 1)][:3]
        if not i:
            return self.keys[0][:3]
        a, b = self.keys[i-1], self.keys[i]
        t = (frame - a[3]) / (b[3] - a[3])
        return tuple(x + (y - x) * t for x, y in zip(a[:3], b[:3]))


def animated_uv(mode, matrix, positions, scales, rotations):
    """Merge the three timelines at authored knots, before composing the UVs."""
    if mode not in (1, 4) or len(matrix) != 12 or not all(map(isfinite, matrix)):
        raise ValueError("unsupported animated texture basis")
    pos, size, turn = (VectorKeys(data) for data in (positions, scales, rotations))
    times = {}
    for curve in (pos, size, turn):
        for frame in curve.times:
            times[frame] = max(times.get(frame, 0),
                               bisect_right(curve.times, frame) - bisect_left(curve.times, frame))
    lengths = tuple(hypot(*matrix[i:i+3]) for i in (0, 3, 6))
    if scales and not rotations and not all(lengths[:2]):
        raise ValueError("cannot recover texture axes for animated scale")
    if rotations:
        kind = UV_ROTATE_CENTER if mode == 1 else UV_ROTATE_ORIGIN
    elif mode == 1 and positions and scales:
        kind = UV_CENTER
    else:
        kind = UV_KEYS
    keys = []
    for frame in sorted(times):
        for repeat in range(times[frame]):
            p = pos.at(frame, repeat, matrix[9:])
            s = size.at(frame, repeat, lengths)
            if rotations:
                angles = turn.at(frame, repeat, ())
                keys.append((*p[:2], *s[:2], *angles, frame))
                continue
            basis = list(matrix[:9])
            if scales:
                for row in range(2):
                    for axis in range(2):
                        basis[row*3 + axis] *= s[row] / lengths[row]
            # Centering multiplies the translation by the basis. Delay that
            # product until sampling when both vary across the same interval.
            affine = uv_transform(4 if kind == UV_CENTER else mode, tuple(basis) + tuple(p))
            keys.append((*affine, frame))
    return kind, tuple(keys)


def legacy_material_keys(body, bases=None, name=b"", owners=None, driven=False):
    """Resolve GH1 MatAnim 5 texture and transform keys by stage.

    bases maps stage numbers to the material's (texgen, texture matrix).
    """
    seen = set()
    while True:
        if name in seen:
            raise ValueError("cyclic material key owner")
        r = Reader(body)
        if r.word() != 5:
            raise ValueError("expected MatAnim 5")
        driver = legacy_clock(r)
        material = r.string()
        if not seen:
            target = material
            if not driven and driver != (FrameFilter(), ()):
                raise ValueError("MatAnim needs a resolved animation clock and child drivers")
        seen.add(name)
        stages = []
        for _ in range(r.word()):
            vectors = tuple(r.take(16 * r.word()) for _ in range(3))
            images = tuple((r.string(), unpack_from("<f", r.take(4))[0]) for _ in range(r.word()))
            stages.append((*vectors, images))
        owner = r.string()
        if r.word() or r.word() or r.at != len(body):
            raise ValueError("unsupported shared MatAnim color keys")
        if not owner or owner == name:
            break
        if owners is None:
            raise ValueError("unresolved MatAnim owner")
        name, body = owner, owners[b"MatAnim", owner]
    channels = []
    for stage, (positions, scales, rotations, images) in enumerate(stages):
        if positions or scales or rotations:
            if not bases or stage not in bases:
                raise ValueError("missing animated texture basis")
            mode, matrix = bases[stage]
            kind, keys = animated_uv(mode, matrix, positions, scales, rotations)
            channels.append(MaterialKeys(target, stage, kind, keys))
        if images:
            channels.append(MaterialKeys(target, stage, TEXTURE, images))
    return tuple(channels)


class Rig:
    def __init__(self, source, extra_nodes=None, section=None):
        self.source = source
        self.external = None  # default resolver for textures outside the scene
        self.section = section
        self.meshes = {}
        self.groups = {}
        self.environments = {}
        self.lights = {}
        self.instances = {}
        self.attached_meshes = {}
        self.attachment_owners = {}
        self.objects = dict(extra_nodes or {})
        legacy, parents = {}, {}
        for (kind, name), body in source.objects.items():
            if kind == b"Environ" and source.version != 10:
                continue
            if kind not in (b"Trans", b"Mesh", b"Group", b"View", b"Environ", b"Light"):
                continue
            if kind == b"Light" and name in (extra_nodes or {}):
                continue
            if not name or name in self.objects:
                raise ValueError(f"ambiguous transform {name!r}")
            if kind == b"Trans":
                self.objects[name] = node(body, source.version)
                continue
            if kind == b"Light":
                self.objects[name], children, self.lights[name] = light_node(name, body, source.version)
                if source.version == 10:
                    legacy[name] = children
                continue
            if kind == b"Environ":
                # Visibility cues share the motion node index space. Environ
                # has no transform of its own and does not parent its lights.
                identity = (1., 0., 0., 0., 1., 0., 0., 0., 1., 0., 0., 0.)
                self.objects[name] = Node(identity, identity, 0, b"", 0, b"")
                self.environments[name] = environment(body)
                continue
            if kind == b"Mesh":
                item = read_mesh(body, source.version)
                self.meshes[name] = self.objects[name] = item
                old = unpack_from("<II", body) == (25, 8)
            else:
                self.objects[name], item = group(body, source.version)
                self.groups[name] = item
                old = unpack_from("<I", body)[0] == 7
            if old:
                legacy[name] = item.children
        held = set()
        if section is not None:
            if section not in self.groups or section not in legacy:
                raise ValueError("missing GH1 section View")
            # VenueSection polls transform children depth-first. The first
            # visit clears the dirty flag, even for multiply listed children.
            pending = [(section, b"")]
            while pending:
                name, parent = pending.pop()
                if name in parents or name not in legacy:
                    continue
                parents[name] = parent
                pending.extend((child, name) for child in reversed(legacy[name]))
            held = legacy.keys() - parents.keys()
        else:
            for name, children in legacy.items():
                for child in children:
                    if child and child != name and parents.setdefault(child, name) != name:
                        raise ValueError(f"multiple parents for {child!r}, specify the section View")
        for name in legacy:
            obj = self.objects[name]
            self.objects[name] = replace(obj, parent=parents.get(name, b""),
                                         local=obj.world if name in held else obj.local)
            if name in self.meshes:
                self.meshes[name] = self.objects[name]
        self.nodes, self.parents, self.rest = hierarchy(self.objects)
        self.held = {self.nodes[n] for n in held}
        self.skins, self.bindings = {}, {}
        for name, mesh in self.meshes.items():
            if mesh.bone_data:
                r = Reader(mesh.bone_data)
                bones = [r.string() for _ in range(4)]
                matrices = [VERTEX.unpack(r.take(48)) for _ in range(4)]
                skin = tuple((self.nodes[b], m) if b else None for b, m in zip(bones, matrices))
                self.bindings[name] = self.skins.setdefault(skin, len(self.skins))

    def attach(self, name, actor, parent, *, roots=None, draw_order=0., external=None, tables=None):
        """Mount a separate actor or prop directory without rebinding existing node IDs.

        The returned local-name map can be passed directly to character(). The
        instance name is a drawable root, independent of its transform anchor.
        """
        if (not name or b"/" in name or name in self.nodes or parent not in self.nodes
                or actor is self or actor.instances or not isfinite(draw_order)):
            raise ValueError("invalid rig attachment")
        prefix = name + b"/"
        if any(key.startswith(prefix) for key in self.nodes):
            raise ValueError("ambiguous rig namespace")
        order, spans = actor.draw_list(roots)
        if not order or any(key not in actor.meshes for key in order):
            raise ValueError("expected an actor draw list without environment changes")
        # A separate root lets visibility cues address the entire performer.
        root = len(self.nodes)
        offset = root + 1
        nodes = {key: offset + i for key, i in actor.nodes.items()}
        identity = (1., 0., 0., 0., 1., 0., 0., 0., 1., 0., 0., 0.)
        self.objects[name] = Node(identity, identity, 0, b"", 0, parent)
        self.groups[name] = Group((), True, (), draw_order, b"", b"")
        self.nodes[name] = root
        self.nodes.update((prefix + key, i) for key, i in nodes.items())
        self.parents.append(self.nodes[parent])
        self.parents.extend(root if p == NONE else offset + p for p in actor.parents)
        self.rest.append(identity)
        self.rest.extend(actor.rest)
        skins = {}
        for skin, index in actor.skins.items():
            palette = tuple((offset + b[0], b[1]) if b else None for b in skin)
            skins[index] = self.skins.setdefault(palette, len(self.skins))
        for key, mesh in actor.meshes.items():
            target = prefix + key
            self.attached_meshes[target] = replace(mesh, owner=prefix + mesh.owner if mesh.owner else b"",
                                                   material=(name, mesh.material) if mesh.material else b"")
            if key in actor.bindings:
                self.bindings[target] = skins[actor.bindings[key]]
        self.instances[name] = (Textures(actor.source, external or actor.external, tables),
                                tuple(prefix + key for key in order),
                                tuple((a, b, prefix + key, show) for a, b, key, show in spans))
        owner = parent.split(b"/", 1)[0]
        if owner in self.instances and owner != name:
            self.attachment_owners[name] = (owner, *self.attachment_owners.get(owner, ()))
        return nodes

    def animation(self, name, driven=False):
        tracks, owner, tail = transform(self.source.objects[b"TransAnim", name],
                                        self.nodes, self.source.version, name,
                                        self.source.objects, driven)
        return tuple(c for c in tracks if c.node not in self.held), owner, tail

    def material_animation(self, name, bases=None, driven=False):
        return legacy_material_keys(self.source.objects[b"MatAnim", name], bases, name,
                                    self.source.objects, driven)

    def section_tracks(self, root, scripted=(), bases=None):
        """Walk GH1 animation ownership in source order, independent of drawing.

        Script-driven objects receive their clocks separately. Only adjacent
        tracks with the same filter chain may share a play without reordering.
        """
        if self.source.version != 10 or (b"View", root) not in self.source.objects:
            raise ValueError("expected a GH1 View driver")
        kinds = {}
        for kind, name in self.source.objects:
            if kind == b"View" or kind.endswith(b"Anim") or kind == b"ParticleSys":
                if name in kinds:
                    raise ValueError("ambiguous animation name")
                kinds[name] = kind
        excluded = set(scripted)
        groups = []
        active = set()
        stack = [(root, ())]
        while stack:
            name, path = stack.pop()
            if path is None:
                active.remove(name)
                continue
            if name in active:
                raise ValueError("cyclic animation driver")
            kind = kinds.get(name)
            if kind not in (b"View", b"TransAnim", b"MatAnim"):
                raise ValueError(f"unresolved animation driver {name!r}")
            r = Reader(self.source.objects[kind, name])
            r.word()
            clock, children = legacy_clock(r)
            if clock != FrameFilter():
                path += (clock,)
            if kind == b"TransAnim":
                channels = self.animation(name, driven=True)[0]
            elif kind == b"MatAnim":
                channels = self.material_animation(name, (bases or {}).get(name), driven=True)
            else:
                channels = ()
            if channels:
                if not groups or groups[-1][0] != path:
                    groups.append((path, []))
                groups[-1][1].extend(channels)
            if children:
                active.add(name)
                stack.append((name, None))
                stack.extend((child, path) for child in reversed(children)
                             if child and child not in excluded)
        return groups

    def draw_list(self, roots=None):
        """Flatten draw ownership separately from transform parenting."""
        drawable = self.groups | self.meshes | self.environments
        auxiliary = {name for kind, name in self.source.objects
                     if kind.endswith(b"Anim") or kind in (b"Trans", b"AnimFilter", b"Cam", b"Light")}
        listed = set()
        children = {}
        for name, item in drawable.items():
            members = item.draws
            if name in self.groups and item.owner and item.owner != name:
                members = self.groups[item.owner].draws + members
            children[name] = tuple(n for n in members if n and n not in auxiliary)
            listed.update(children[name])
        if roots is None and self.section is not None:
            roots = (self.section, *self.instances)
        automatic = roots is None
        if automatic:
            if self.source.version == 10:
                raise ValueError("GH1 requires an explicit top View")
            roots = sorted((n for n in self.objects if n in drawable and n not in listed),
                           key=lambda n: drawable[n].draw_order)
        order, spans, active, visited = [], [], set(), set()
        # A drawable can occur in multiple branches. Only the current ancestry
        # detects a cycle, and each occurrence has its own visibility interval.
        stack = [(name, None) for name in reversed(tuple(roots))]
        while stack:
            name, start = stack.pop()
            if name not in drawable:
                raise ValueError(f"unresolved drawable {name!r}")
            item = drawable[name]
            if start is not None:
                active.remove(name)
                if start < len(order):
                    spans.append((start, len(order), name, item.showing))
                continue
            if name in active:
                raise ValueError(f"cyclic draw group {name!r}")
            visited.add(name)
            if name in self.instances:
                _, meshes, visibility = self.instances[name]
                first = len(order)
                order.extend(meshes)
                # Props can sort separately from the performer. Keep their
                # visibility dependent on every containing instance.
                for owner in self.attachment_owners.get(name, ()):
                    spans.append((first, len(order), owner, self.groups[owner].showing))
                spans.append((first, len(order), name, item.showing))
                spans.extend((first+a, first+b, key, show) for a, b, key, show in visibility)
                continue
            if name in self.environments:
                active.add(name)
                stack.append((name, len(order)))
                order.append(name)
                stack.extend((child, None) for child in reversed(children[name]))
                continue
            if name in self.meshes:
                order.append(name)
            if children[name]:
                active.add(name)
                stack.append((name, len(order)))
                stack.extend((child, None) for child in reversed(children[name]))
        if automatic and visited != drawable.keys():
            raise ValueError("cyclic draw group without a root")
        return tuple(order), tuple(spans)

    def banks(self, order=None, clips=(), plays=(), overrides=None, external=None, tables=None,
              templates=None, animated=(), lighting=None, section_clock=None, scripted=(), bases=None,
              switched=(), task_only=()):
        """Expand selected roots in order, or all ungrouped GH2 drawables.

        GH1 sections follow the active chart unless supplied a fixed clock.
        """
        textures = Textures(self.source, external, tables)
        meshes = self.meshes | self.attached_meshes
        passes, ids, chains = [], {}, {}
        order, spans = self.draw_list(order)
        environments = {}
        for name in order:
            if name in self.environments and name not in environments:
                if not lighting or not isinstance(lighting.get(name), Lighting):
                    raise ValueError(f"unresolved lighting for {name!r}")
                environments[name] = lighting[name]
        templates = {role: tuple(names) for role, names in (templates or {}).items()}
        for draw in (order, *templates.values()):
            for name in draw:
                if name in environments:
                    continue
                mesh = meshes[name]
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
                            scope, key = current if isinstance(current, tuple) else (None, current)
                            local = self.instances[scope][0] if scope else textures
                            body = local.source.objects[b"Mat", key]
                            item, tail = read_pass(body, local.source.version, local)
                            r = Reader(tail)
                            following = r.string()
                            if following and scope:
                                following = (scope, following)
                            intensify, cull = r.take(2)
                            r.take(20)  # emissive multiplier and specular parameters
                            maps = [r.string() for _ in range(5)]
                            per_pixel, normalize = r.take(2)
                            stencil = r.word() if local.source.version == 25 else 0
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
        geo, groups = geometry(meshes, order, self.nodes, chains, self.bindings,
                               templates, spans, environments)
        # Collect every keyed texture before assigning stable bank indices.
        # Secondary passes may be referenced directly by their authored name.
        clips = [tuple(clip) for clip in clips]
        plays = list(plays)
        switched = tuple(dict.fromkeys(switched))
        if self.section is not None or section_clock is not None:
            clock = tuple(section_clock) if section_clock is not None else None
            drivers = []
            for filters, channels in self.section_tracks(self.section, set(scripted).union(switched), bases):
                drivers.append(Play(len(clips), clock, filters=filters))
                clips.append(channels)
            plays = drivers + plays
        # switch_anim supplies its own frame after the target's filters.
        # Keep these tracks outside automatic plays until the first cue.
        ranges = {}
        first = sum(map(len, clips))
        for name in switched:
            if (b"TransAnim", name) in self.source.objects:
                channels = self.animation(name, driven=True)[0]
            elif (b"MatAnim", name) in self.source.objects:
                channels = self.material_animation(name, (bases or {}).get(name), driven=True)
            else:
                raise ValueError(f"unresolved switch_anim target {name!r}")
            if not channels:
                raise ValueError(f"empty switched animation {name!r}")
            ranges[name] = first, len(channels)
            # GH1's switch_anim bypasses the object's own filter. Targets
            # driven only by tasks still apply it after the task clock.
            if name in task_only:
                kind = b"TransAnim" if (b"TransAnim", name) in self.source.objects else b"MatAnim"
                reader = Reader(self.source.objects[kind, name])
                if reader.word() not in (4, 5):
                    raise ValueError("expected legacy animation task target")
                clock, children = legacy_clock(reader)
                if children:
                    raise ValueError("unresolved animation task children")
                ranges[name] += (clock,)
            clips.append(channels)
            first += len(channels)
        def texture_scope(channel):
            if isinstance(channel.material, tuple):
                return self.instances[channel.material[0]][0]
            return textures

        keyed = list(animated)
        for clip in clips:
            for channel in clip:
                if isinstance(channel, MaterialKeys) and channel.kind == TEXTURE:
                    local = texture_scope(channel)
                    keyed.extend(local[n] for n, frame in channel.keys if n)
        tex, images = bank(passes, keyed)
        targets = {name: values[0] for name, values in ids.items()}
        targets.update(chains)
        resolved = []
        for clip in clips:
            channels = []
            for channel in clip:
                if isinstance(channel, MaterialKeys):
                    local = texture_scope(channel)
                    bound = channel.resolve(targets, local, images)
                    if channel.kind == TEXTURE and passes[bound.node].flags & WRAP:
                        for n, frame in channel.keys:
                            if n:
                                t = local[n]
                                if (extent(t.width), extent(t.height)) != (t.width, t.height):
                                    raise ValueError("animated repeating texture requires padding")
                    channel = bound
                channels.append(channel)
            resolved.append(channels)
        anim = motion(self.parents, self.rest, self.skins, resolved, plays, len(passes), len(images))
        return Banks(geo, tex, anim, groups, images, chains, ranges)


@dataclass
class Banks:
    geometry: bytes
    textures: bytes
    motion: bytes
    groups: dict
    images: dict
    materials: dict
    drivers: dict
