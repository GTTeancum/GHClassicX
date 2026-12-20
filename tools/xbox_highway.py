"""Compile the selected venue and its rigid per-player track and HUD groups."""

from dataclasses import dataclass
from math import isfinite
from struct import pack, pack_into
from zlib import crc32

from xbox_geometry import geometry


@dataclass(frozen=True)
class CameraBox:
    node: str
    near: float
    far: float
    fov: float
    depth: tuple
    viewport: tuple

    def encode(self, nodes):
        start, end = self.depth
        left, top, right, bottom = self.viewport
        if not (self.near < self.far and 0 <= self.fov < 3.14159265
                and (not self.fov or self.near > 0) and 0 <= start <= end <= 1
                and 0 <= left < right <= 1 and 0 <= top < bottom <= 1
                and isfinite(self.near) and isfinite(self.far)):
            raise ValueError(f"invalid track camera {self.node}")
        return pack("<I9f", nodes[self.node], self.near, self.far, self.fov,
                    start, end, left, top, right, bottom)


def roles():
    # Exact track::Layout field order. Multiple roles can name the same group.
    yield from ("surface.normal", "surface.powered", "line.beat", "line.measure")
    for kind, styles in (
        ("head", ("normal", "hammer", "star", "star_hammer", "powered",
                  "powered_hammer", "powered_star", "powered_star_hammer")),
        ("tail", ("normal", "star", "powered", "released")),
        ("button", ("up", "down")),
        ("flame", ("normal", "powered")),
    ):
        for style in styles:
            for fret in ("green", "red", "yellow", "blue", "orange"):
                yield f"{kind}.{style}.{fret}"
    yield from ("panel.normal", "panel.powered")
    for counter in ("score", "streak", "multiplier"):
        for digit in range(10):
            yield f"{counter}.{digit}"
    yield from ("energy", "crowd")


@dataclass(frozen=True)
class TrackLayout:
    board: CameraBox
    hud: CameraBox
    frets: tuple
    horizon: float
    behind: float
    tail_unit: float
    burst_samples: int
    counters: dict  # rightmost digit x, y, z and spacing
    parts: dict

    def encode(self, nodes, groups):
        values = (*self.frets, self.horizon, self.behind, self.tail_unit)
        if (len(self.frets) != 5 or len(set(self.frets)) != 5
                or not all(map(isfinite, values)) or self.horizon <= 0 or self.behind < 0
                or self.tail_unit <= 0 or not 0 < self.burst_samples <= 0xffffffff):
            raise ValueError("invalid track dimensions or hit duration")
        data = bytearray(self.board.encode(nodes) + self.hud.encode(nodes))
        data.extend(pack("<8fI", *values, self.burst_samples))
        for name in ("score", "streak", "multiplier"):
            x, y, z, step = self.counters[name]
            if not step or not all(map(isfinite, (x, y, z, step))):
                raise ValueError(f"invalid {name} digit placement")
            data.extend(pack("<4f", x, y, z, step))
        for role in roles():
            if role not in self.parts or self.parts[role] not in groups:
                raise ValueError(f"missing track mesh group for {role}")
            data.extend(pack("<II", *groups[self.parts[role]]))
        if len(data) != 1108:
            raise ValueError("incorrect GXH1 layout stride")
        return data


def highway(meshes, order, nodes, materials, skins, templates, layouts):
    """Return matching GXG3 and GXH1 payloads for one stage and seat count."""
    if len(layouts) not in (1, 2) or not templates:
        raise ValueError("expected track templates and one or two seat layouts")
    scene, groups = geometry(meshes, order, nodes, materials, skins, templates)
    return scene, layout_bank(nodes, groups, layouts)


def layout_bank(nodes, groups, layouts):
    if len(layouts) not in (1, 2):
        raise ValueError("expected one or two seat layouts")
    bank = bytearray(pack("<4sIII", b"GXH1", len(layouts), 1108, 0))
    for layout in layouts:
        bank.extend(layout.encode(nodes, groups))
    pack_into("<I", bank, 12, crc32(bank))
    return bytes(bank)
