"""Cross-reference compiled Xbox scenes and derive shared arena capacities."""

from dataclasses import dataclass
from io import BytesIO
from math import isfinite
from struct import pack, pack_into, unpack_from
from zlib import crc32

from xbox_highway import CameraBox, layout_bank
from xbox_cues import bank, combine_triggers, cue_ids, venue_triggers


@dataclass(frozen=True)
class Cast:
    """Release-local model identifiers, with backing performers in authored order."""
    outfit: str = ""
    guitar: str = ""
    band: tuple[str, ...] = ()

    def mount(self, stage, models, markers, *, hand=None):
        """Attach resolved model directories at stage markers and the guitar socket.

        Each model entry is (rig, draw roots, draw order). Return local bone
        maps for the character clips, preserving the original channel names.
        """
        roles = []
        if self.outfit:
            roles.append((b"lead", "outfit", self.outfit))
        if self.guitar:
            if not self.outfit or not hand:
                raise ValueError("missing guitar attachment")
            roles.append((b"guitar", "guitar", self.guitar))
        roles.extend((f"band{i}".encode(), "band", model) for i, model in enumerate(self.band))
        resolved = []
        for role, kind, model in roles:
            if (kind, model) not in models:
                raise ValueError(f"missing {kind} model {model}")
            rig, roots, order = models[kind, model]
            if kind == "guitar":
                if hand not in models["outfit", self.outfit][0].nodes:
                    raise ValueError("missing guitar socket")
                parent = b"lead/" + hand
            else:
                parent = markers.get(role)
                if parent not in stage.nodes:
                    raise ValueError(f"missing placement for {role!r}")
            resolved.append((role, rig, parent, roots, order))
        return {role: stage.attach(role, rig, parent, roots=roots, draw_order=order)
                for role, rig, parent, roots, order in resolved}


@dataclass(frozen=True)
class Scene:
    id: int  # setlist uses the campaign ID, venue variants have their own IDs
    players: int  # zero for a menu or setlist
    clear: int
    camera: CameraBox
    nodes: dict
    lights: tuple  # ambient, three packed direction vectors, four diffuse vectors
    geometry: bytes
    textures: bytes
    motion: bytes
    layout: bytes
    fonts: tuple = ()
    triggers: tuple = ()
    drivers: dict | None = None
    excitement: tuple | None = None

    @classmethod
    def gameplay(cls, scene_id, rig, clear, camera, lights, layouts, templates, *,
                 script=(), bindings=None, targets=None, triggers=(), excitement=None, **options):
        """Build the stage, highway and animation slots from a single rig."""
        drivers = {name: (name,) for kind, name in rig.source.objects
                   if kind in (b"TransAnim", b"MatAnim")}
        drivers.update(targets or {})
        scripted = venue_triggers(script, bindings, drivers, players=len(layouts), nodes=rig.nodes)
        triggers = combine_triggers(triggers, scripted)
        if any(t.track is None and 5*len(layouts) <= t.event < 10 for t in triggers):
            raise ValueError("live hit trigger references missing player")
        actions = [action for trigger in triggers for step in trigger.steps + trigger.parallel
                   for action in step.animations]
        switched = dict.fromkeys(action.target for action in actions)
        direct = {action.target for action in actions if action.duration is None}
        banks = rig.banks(templates=templates, switched=switched,
                          task_only=switched.keys() - direct, **options)
        layout = layout_bank(rig.nodes, banks.groups, layouts)
        return cls(scene_id, len(layouts), clear, camera, rig.nodes, lights,
                   banks.geometry, banks.textures, banks.motion, layout,
                   triggers=triggers, drivers=banks.drivers, excitement=excitement)


def word(data, at):
    return unpack_from("<I", data, at)[0]


def add_bank(packs, tag, data, offset):
    if len(data) < 16 or data[:4] != tag or (tag != b"GXH1" and word(data, 4) != len(data)):
        raise ValueError(f"bad {tag!r} bank")
    expected = word(data, offset)
    crc = crc32(bytes(4), crc32(data[:offset]))
    if crc32(memoryview(data)[offset + 4:], crc) != expected:
        raise ValueError(f"invalid {tag!r} checksum")
    index, start, length, _ = packs.add(tag, BytesIO(data))
    return pack("<4I", index, start, length, expected)


class Scenes:
    def __init__(self, packs, scenes, games, longest, placements):
        self.pending = {}
        self.kinds = {}
        self.rigid = {}
        self.nodes = {}
        self.peak = [0, 0, 0, 0]
        papers = set()
        seats = set()
        scenes = tuple(scenes)
        ids = cue_ids(scenes)
        for s in scenes:
            if not s.id or s.id in self.pending or s.players not in (0, 1, 2):
                raise ValueError("invalid or duplicate scene ID")
            if len(s.lights) != 8 or any(len(v) != 4 or not all(map(isfinite, v)) for v in s.lights):
                raise ValueError("invalid scene lighting")
            if len(s.nodes) != word(s.motion, 8) or set(s.nodes.values()) != set(range(len(s.nodes))):
                raise ValueError("motion node table mismatch")
            if not s.players and (s.triggers or s.drivers):
                raise ValueError("chart triggers require a gameplay scene")
            raw = bytearray(pack("<4s7I", b"GXS2", 0, 0, s.id, 0, s.players, len(s.fonts), s.clear))
            raw.extend(s.camera.encode(s.nodes))
            raw.extend(pack("<32f", *(n for v in s.lights for n in v)))
            raw.extend(add_bank(packs, b"GXG3", s.geometry, 28))
            raw.extend(add_bank(packs, b"GXT2", s.textures, 28))
            raw.extend(add_bank(packs, b"GXM3", s.motion, 28))
            texture = len(s.textures)
            if s.players:
                if (s.fonts or word(s.layout, 4) != s.players or word(s.layout, 8) != 1108 or
                        len(s.layout) != 16 + 1108 * s.players):
                    raise ValueError("invalid gameplay layout")
                raw.extend(add_bank(packs, b"GXH1", s.layout, 12))
                # placements already bounds every note head on both lanes.
                # Each head has at most one pending chain, regardless of delays.
                cues = bank(s.triggers, s.nodes, ids, s.drivers, word(s.motion, 16),
                            hit_capacity=placements, excitement=s.excitement, players=s.players)
                raw.extend(add_bank(packs, cues[:4], cues, 8))
                seats.add(s.players)
                used = len(cues) + len(s.nodes)
                if cues[:4] in (b"GXQ6", b"GXQ7") and word(cues, 36):
                    used = ((used + 7) & ~7) + word(cues, 36) * 16
                scratch = placements * 36 + ((used + 3) & ~3)
            elif not s.layout and not s.fonts:
                scratch = 0
            elif s.id not in games:
                if not 1 <= len(s.fonts) <= 64 or len(s.layout) != 16 + word(s.layout, 12)*64:
                    raise ValueError("invalid menu labels")
                raw.extend(add_bank(packs, b"GXD1", s.layout, 8))
                for font in s.fonts:
                    raw.extend(add_bank(packs, b"GXF1", font, 8))
                    texture = ((texture + 3) & ~3) + len(font)
                texture = ((texture + 3) & ~3) + len(s.layout)
                scratch = 128*32 + word(s.layout, 12)*32*max(32, longest)
            else:
                if not 1 <= len(s.fonts) <= 64 or s.id not in games or len(s.layout) < 524:
                    raise ValueError("invalid setlist scene")
                papers.add(s.id)
                raw.extend(add_bank(packs, b"GXP1", s.layout, 8))
                for font in s.fonts:
                    raw.extend(add_bank(packs, b"GXF1", font, 8))
                    texture = ((texture + 3) & ~3) + len(font)
                texture = ((texture + 3) & ~3) + len(s.layout)
                # Up to two labels per paper line. Each UTF-8 byte can
                # contribute at most one quad. Include both local headings.
                heading = max(map(len, s.layout[520:].split(b"\0")))
                scratch = 128 * 32 * (1 + max(longest, heading))
            use = (len(s.geometry), texture, len(s.motion) + word(s.motion, 24), scratch)
            self.peak = list(map(max, self.peak, use))
            pack_into("<I", raw, 4, len(raw))
            self.pending[s.id] = raw
            self.kinds[s.id] = s.players if s.players else ("list" if s.id in games else "menu")
            draw_at = word(s.geometry, 16)
            self.rigid[s.id] = bytes(unpack_from("<II", s.geometry, draw_at + 20*i + 12) == (0, 2)
                                     for i in range(word(s.geometry, 12)))
            self.nodes[s.id] = s.nodes
        if papers != games or seats != {1, 2}:
            raise ValueError("missing campaign setlist or seat layout")

    def publish(self, stage, catalog_crc, gameplay):
        mesh, textures, motion, scratch = self.peak
        limits = mesh, textures, motion, gameplay, scratch
        if any(not 0 < value <= cap << 20 for value, cap in zip(limits, (6, 10, 4, 2, 2))):
            raise ValueError(f"scene residency exceeds stock Xbox allocation: {limits}")
        for key, data in self.pending.items():
            pack_into("<I", data, 16, catalog_crc)
            pack_into("<I", data, 8, 0)
            pack_into("<I", data, 8, crc32(data))
            path = stage / f"{key:08X}.GXS"
            path.write_bytes(data)
            if path.read_bytes() != data:
                raise ValueError("scene descriptor readback failed")
        data = pack("<4s6I", b"GXB1", catalog_crc, *limits)
        data += pack("<I", crc32(data))
        path = stage / "00000000.GXB"
        path.write_bytes(data)
        if path.read_bytes() != data:
            raise ValueError("allocation table readback failed")
        return dict(meshes=mesh, textures=textures, motion=motion, gameplay=gameplay,
                    scratch=scratch, scenes=len(self.pending))
