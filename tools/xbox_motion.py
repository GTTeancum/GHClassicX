"""Compile Milo motion tracks and a resolved rig into a resident Xbox bank."""

from bisect import bisect_right
from dataclasses import dataclass
from fractions import Fraction
from math import isfinite
from struct import Struct, pack, pack_into, unpack_from, iter_unpack
from zlib import crc32

from xbox_charts import HEADER as CHART, EVENT, RATE
from xbox_geometry import Reader


HEADER = Struct("<4s9I")
TRACK = Struct("<IIIIff")
PLAY = Struct("<9I")
CLOCK = Struct("<2I")
FILTER = Struct("<4fI")
NONE = 0xffffffff
LIMIT = 4 * 1024 * 1024
POSITION, SCALE, ROTATION, PACKED, X, Y, Z, PATH, SPLINE, TURN = range(10)
TEXTURE, TINT, UV_KEYS, UV_CENTER, UV_ROTATE_CENTER, UV_ROTATE_ORIGIN = range(10, 16)
FORMATS = ("3f", "3f", "4f", "4h", "f", "f", "f", "4f", "4f", "5f",
           "If", "5f", "7f", "7f", "8f", "8f")
KINDS = {b"pos": POSITION, b"scale": SCALE, b"quat": ROTATION,
         b"rotx": X, b"roty": Y, b"rotz": Z}


@dataclass(frozen=True)
class Channel:
    node: int
    kind: int
    data: bytes
    start: float = 0.
    end: float = 0.


@dataclass(frozen=True)
class MaterialKeys:
    """Named keys resolved after the scene's draw passes have been assigned.

    Each key ends with the source frame. Texture keys start with a Tex name,
    tint with RGBA and UV with the six coefficients in Material.uv order.
    UV_CENTER keeps the untranslated pivot. Rotating stages carry X/Y
    translation and scale followed by the three unwrapped Euler angles.
    """
    material: bytes | tuple[bytes, bytes]  # standalone or (instance, local material)
    stage: int
    kind: int
    keys: tuple

    def resolve(self, passes, textures, images):
        if (not TEXTURE <= self.kind < len(FORMATS) or not self.keys or
                self.material not in passes or not 0 <= self.stage < len(passes[self.material])):
            raise ValueError("invalid animated material stage")
        values = self.keys
        if self.kind == TEXTURE:
            values = ((images[textures[name]] if name else NONE, frame) for name, frame in values)
        layout = Struct("<" + FORMATS[self.kind])
        return Channel(passes[self.material][self.stage], self.kind,
                       b"".join(layout.pack(*value) for value in values))


@dataclass(frozen=True)
class Clip:
    start: float
    end: float
    rate: float
    lead: float
    channels: tuple
    transitions: tuple
    events: tuple


@dataclass(frozen=True)
class FrameFilter:
    scale: float = 1.
    offset: float = 0.
    low: float = 0.
    high: float = 0.
    loop: bool = False

    def encode(self):
        values = (self.scale, self.offset, self.low, self.high)
        if not all(map(isfinite, values)) or self.low > self.high or self.loop not in (0, 1):
            raise ValueError("invalid animation filter")
        return FILTER.pack(*values, self.loop)


@dataclass(frozen=True)
class Play:
    # Piecewise mapping of absolute chart samples to source frames or beats.
    # Include tempo changes and both endpoints. The last sample is exclusive.
    clip: int
    # None selects the current chart's 480-frames-per-beat venue clock.
    clock: tuple | None
    fade_in: int = 0
    fade_out: int = 0
    filters: tuple = ()


class BeatClock:
    """Map clip beats through the exact tempo segments used for GXC1."""

    def __init__(self, chart):
        magic, division, tracks, rate, count, size, reserved = CHART.unpack_from(chart)
        base = CHART.size + EVENT.size * count
        if (magic != b"GXC1" or rate != RATE or not division or not tracks or
                reserved or base + size != len(chart)):
            raise ValueError("invalid chart for motion timing")
        self.division = division
        self.ticks, self.elapsed, self.tempos = [0], [0], [500000]
        for sample, tick, track, status, meta, offset in EVENT.iter_unpack(memoryview(chart)[CHART.size:base]):
            if track or status != 255 or meta != 81:
                continue
            if offset + 4 > size:
                raise ValueError("invalid tempo offset")
            length, = unpack_from("<I", chart, base + offset)
            if offset + 4 + length > size or tick < self.ticks[-1]:
                raise ValueError("invalid tempo event")
            if length < 3:
                continue
            if self.sample(tick) != sample:
                raise ValueError("chart tempo and sample clock disagree")
            start = base + offset + 4
            tempo = int.from_bytes(chart[start:start + 3], "big")
            if not tempo or tempo == self.tempos[-1]:
                continue
            if tick != self.ticks[-1]:
                self.elapsed.append(self.elapsed[-1] + (tick - self.ticks[-1]) * self.tempos[-1])
                self.ticks.append(tick)
                self.tempos.append(tempo)
            else:
                self.tempos[-1] = tempo

    def sample(self, tick):
        i = bisect_right(self.ticks, tick) - 1
        if i < 0:
            raise ValueError("negative chart tick")
        elapsed = self.elapsed[i] + (tick - self.ticks[i]) * self.tempos[i]
        denominator = self.division * 1000000
        return (elapsed * RATE + denominator // 2) // denominator

    def venue(self, end_tick):
        """GH1 Arena::Poll advances 480 animation frames per quarter note."""
        if end_tick <= 0:
            raise ValueError("invalid venue duration")
        points = {self.sample(t): float(Fraction(480 * t, self.division))
                  for t in (*self.ticks[:bisect_right(self.ticks, end_tick)], end_tick)}
        if len(points) < 2:
            raise ValueError("venue shorter than one sample")
        return tuple(points.items())

    def play(self, index, clip, tick, speed=1, fade_in=0, fade_out=0):
        """Place a complete clip at its event tick, including hand lead-in."""
        speed = Fraction(speed)
        if speed <= 0 or clip.end <= clip.start:
            raise ValueError("invalid clip beat span")
        origin = Fraction(tick) - Fraction(clip.lead) * self.division
        end = origin + (Fraction(clip.end) - Fraction(clip.start)) * self.division / speed
        start = max(origin, 0)
        if end <= start:
            raise ValueError("clip falls entirely before the chart")
        points = {}
        for at in (start, *self.ticks[bisect_right(self.ticks, start):bisect_right(self.ticks, end)], end):
            points[self.sample(at)] = float(Fraction(clip.start) + (at - origin) * speed / self.division)
        if len(points) < 2:
            raise ValueError("clip shorter than one output sample")
        return Play(index, tuple(points.items()), fade_in, fade_out)


def character(body, nodes, gh1=False):
    """Read AnimClip or CharClipSamples, transposing to per-channel arrays."""
    r = Reader(body)
    transitions, events = [], []
    lead = 0.
    if gh1:
        r.string()
        r.string()
        if r.word() < 17:
            raise ValueError("unsupported AnimClip revision")
        start, end, rate = unpack_from("<3f", r.take(12))
        r.take(8)
        lead, = unpack_from("<f", r.take(4))
        rev = r.word()
    else:
        rev = r.word()
        if r.word() != 5:
            raise ValueError("unsupported CharClip revision")
        r.take(9)
        start, end, rate = unpack_from("<3f", r.take(12))
        r.take(17)
        for _ in range(r.word()):
            target = r.string()
            jumps = tuple(iter_unpack("<2f", r.take(8 * r.word())))
            transitions.append((target, jumps))
        events.extend(((start, r.string()), (end, r.string())))
        for _ in range(r.word()):
            frame, = unpack_from("<f", r.take(4))
            events.append((frame, r.string()))
    if not all(map(isfinite, (start, end, rate, lead))) or end < start:
        raise ValueError("invalid clip timing")
    sets = []
    for _ in range(2 if gh1 or rev < 8 else 3):
        names = r.names()
        if rev >= 10:
            r.take(40)
            compressed, count = r.word(), r.word()
        else:
            count, compressed = r.word(), r.word()
        fields, stride = [], 0
        for name in names:
            bone, suffix = name.rsplit(b".", 1)
            kind = KINDS[suffix]
            if compressed and kind == ROTATION:
                kind = PACKED
            short = compressed and X <= kind <= Z
            width = 2 if short else Struct("<" + FORMATS[kind]).size
            fields.append((nodes[bone], kind, stride, width, short))
            stride += width
        sets.append((fields, stride, count))
    channels = []
    for fields, stride, count in sets:
        data = r.take(stride * count)
        if not count:
            continue
        for node, kind, offset, size, short in fields:
            values = b"".join(data[i:i + size] for i in range(offset, len(data), stride))
            if short:
                values = b"".join(pack("<f", x / 1638.4) for x, in iter_unpack("<h", values))
            channels.append(Channel(node, kind, values, start, end))
    return Clip(start, end, rate, lead, tuple(channels), tuple(transitions), tuple(events))


def legacy_clock(r):
    """Read the Anim 0 header shared by GH1 Views and animation objects."""
    if r.word() != 0:
        raise ValueError("expected Anim 0")
    scale, offset, low, high, loop = 1., 0., 0., 0., False
    for _ in range(r.word()):
        kind = r.word()
        values = unpack_from("<ff", r.take(8))
        if kind == 0:
            scale, offset = values
        elif kind == 1:
            low, high = values
            loop = bool(r.take(1)[0])
        elif kind == 4:
            r.take(4)
        elif kind > 4:
            raise ValueError("unknown animation filter")
    return FrameFilter(scale, offset, low, high, loop), r.names()


def transform_keys(body, version=24):
    """Read unbound keys so another instance can borrow them by owner name."""
    r = Reader(body)
    rev = r.word()
    driver = (FrameFilter(), ())
    if rev == 4:
        driver = legacy_clock(r)
        if r.word() != 1:
            raise ValueError("unsupported Draw revision")
        r.take(1)
        r.names()
        r.take(16)
    elif rev == 6:
        r.object_header(version)
        if r.word() != 4:
            raise ValueError("unsupported Anim revision")
        r.take(8)
    else:
        raise ValueError("unsupported TransAnim revision")
    target = r.string()
    turns = r.take(20 * r.word())
    points = r.take(16 * r.word())
    owner = r.string()
    spline = r.take(1)[0] if r.at < len(body) else 0
    return target, turns, points, owner, spline, body[r.at:], driver


def transform(body, nodes, version=24, name=b"", owners=None, driven=False):
    target, turns, points, owner, spline, tail, driver = transform_keys(body, version)
    if not driven and driver != (FrameFilter(), ()):
        raise ValueError("resolve GH1 animation drivers before compiling motion")
    seen = {name}
    key = owner
    while owners is not None and key and key != name:
        if key in seen:
            raise ValueError("cyclic transform key owner")
        seen.add(key)
        name = key
        _, turns, points, key, spline, _, _ = transform_keys(owners[b"TransAnim", name], version)
    tracks = []
    if turns:
        tracks.append(Channel(nodes[target], TURN, turns))
    if points:
        tracks.append(Channel(nodes[target], SPLINE if spline else PATH, points))
    return tuple(tracks), owner, tail


def hierarchy(objects):
    """Assign one parent-first index space for geometry, skin and motion."""
    indices, parents, rest = {}, [], []
    for name in objects:
        path, seen = [], set()
        while name and name not in indices:
            if name in seen:
                raise ValueError("cyclic transform hierarchy")
            seen.add(name)
            path.append(name)
            name = objects[name].parent
        for key in reversed(path):
            item = objects[key]
            parents.append(indices[item.parent] if item.parent else NONE)
            rest.append(item.local)
            indices[key] = len(indices)
    return indices, parents, rest


def motion(parents, rest, skins, clips, plays, pass_count=0, image_count=0):
    """Serialize in layer order. Each skin has up to four (node, bind) slots."""
    nodes = len(parents)
    if not nodes or len(rest) != nodes or any(p != NONE and not 0 <= p < i
                                              for i, p in enumerate(parents)):
        raise ValueError("invalid rig")
    raw = bytearray(HEADER.size)
    for parent in parents:
        raw.extend(pack("<I", parent))
    for matrix in rest:
        if not all(map(isfinite, matrix)):
            raise ValueError("nonfinite transform")
        raw.extend(pack("<12f", *matrix))
    for skin in skins:
        if not 1 <= len(skin) <= 4 or skin[0] is None:
            raise ValueError("missing primary bone")
        for i in range(4):
            if i >= len(skin) or skin[i] is None:
                raw.extend(pack("<I48x", NONE))
            else:
                node, bind = skin[i]
                if not 0 <= node < nodes or not all(map(isfinite, bind)):
                    raise ValueError("invalid skin binding")
                raw.extend(pack("<I12f", node, *bind))
    ranges, tracks = [], []
    for channels in clips:
        ranges.append((len(tracks), len(channels)))
        tracks.extend(channels)
    pass_ids = sorted({c.node for c in tracks if c.kind >= TEXTURE})
    slots = {target: i for i, target in enumerate(pass_ids)}
    for target in pass_ids:
        if not 0 <= target < pass_count:
            raise ValueError("missing animated pass")
        raw.extend(pack("<I", target))
    clocks = dict.fromkeys(tuple(play.clock) for play in plays if play.clock is not None)
    clock_ids = {clock: i for i, clock in enumerate(clocks)}
    at = len(raw)
    clock_at = at + TRACK.size * len(tracks) + PLAY.size * len(plays)
    raw.extend(bytes(clock_at - at + CLOCK.size * len(clocks)))
    for c in tracks:
        if (not 0 <= c.kind < len(FORMATS) or not c.data or
                (c.kind < TEXTURE and not 0 <= c.node < nodes)):
            raise ValueError("invalid animation channel")
        layout = Struct("<" + FORMATS[c.kind])
        previous = -float("inf")
        for v in layout.iter_unpack(c.data):
            if c.kind == TEXTURE and v[0] != NONE and v[0] >= image_count:
                raise ValueError("missing animated image")
            if not all(map(isfinite, v)):
                raise ValueError("nonfinite animation key")
            if c.kind >= PATH:
                if v[-1] < previous:
                    raise ValueError("unsorted key times")
                previous = v[-1]
            if c.kind in (ROTATION, PACKED, TURN) and not any(v[:4]):
                raise ValueError("zero quaternion")
        count = len(c.data) // layout.size
        if not isfinite(c.start) or not isfinite(c.end):
            raise ValueError("nonfinite sample span")
        if c.kind < PATH and count > 1 and not c.start < c.end:
            raise ValueError("zero sample span")
        target = slots[c.node] if c.kind >= TEXTURE else c.node
        TRACK.pack_into(raw, at, target, c.kind, len(raw), count, c.start, c.end)
        raw.extend(c.data)
        at += TRACK.size
    for clock in clocks:
        CLOCK.pack_into(raw, clock_at, len(raw), len(clock))
        clock_at += CLOCK.size
        previous = -1
        for sample, frame in clock:
            if sample <= previous or sample > NONE or not isfinite(frame):
                raise ValueError("invalid clock point")
            raw.extend(pack("<If", sample, frame))
            previous = sample
    for play in plays:
        if not 0 <= play.clip < len(ranges) or (play.clock is not None and len(play.clock) < 2):
            raise ValueError("invalid clip reference or clock")
        first, count = ranges[play.clip]
        if play.clock is None:
            begin, end, clock_id = 0, NONE, NONE
            if play.fade_in or play.fade_out:
                raise ValueError("venue clock requires an unbounded play")
        else:
            begin, end = play.clock[0][0], play.clock[-1][0]
            clock_id = clock_ids[tuple(play.clock)]
        if not count or min(play.fade_in, play.fade_out) < 0 or play.fade_in + play.fade_out > end - begin:
            raise ValueError("invalid clip envelope")
        PLAY.pack_into(raw, at, begin, end, play.fade_in, play.fade_out,
                       first, count, clock_id, len(raw), len(play.filters))
        at += PLAY.size
        for f in play.filters:
            raw.extend(f.encode())
    # Local/world transforms, temporary channels, skin palettes and two
    # copies of image/color/UV state for each animated pass only.
    workspace = nodes * (48 * 2 + 32) + len(skins) * 196 + len(pass_ids) * 88
    if len(raw) + workspace > LIMIT:
        raise ValueError("motion bank exceeds animation arena")
    HEADER.pack_into(raw, 0, b"GXM3", len(raw), nodes, len(skins), len(tracks),
                     len(plays), workspace, 0, len(pass_ids), len(clocks))
    pack_into("<I", raw, 28, crc32(raw))
    return bytes(raw)
