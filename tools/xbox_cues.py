"""Resolve venue triggers once, preserving chart order at equal sample times."""

from dataclasses import dataclass
from math import isfinite
from struct import pack, pack_into, unpack_from
from zlib import crc32

from xbox_charts import HEADER, EVENT
from xbox_highway import CameraBox


@dataclass(frozen=True)
class Change:
    camera: CameraBox | None = None
    lights: tuple | None = None
    fade: int = 0  # lighting transition duration in 48 kHz samples
    visibility: tuple = ()  # (motion node name, -1 inherit / 0 hide / 1 show)


@dataclass(frozen=True)
class Trigger:
    track: str
    event: str | int  # exact MIDI text or note-on pitch
    steps: tuple[Change, ...]  # successive triggers cycle through these steps

    def key(self):
        if not self.track or not self.steps:
            raise ValueError("empty venue trigger")
        if type(self.event) is int and 0 <= self.event <= 127:
            return self.track.encode("ascii"), 1, bytes([self.event])
        if isinstance(self.event, str) and self.event:
            return self.track.encode("ascii"), 0, self.event.encode("ascii")
        raise ValueError("expected MIDI text or note pitch")


def cue_ids(scenes):
    keys = {trigger.key() for scene in scenes for trigger in scene.triggers}
    return {key: i for i, key in enumerate(sorted(keys))}


def index_chart(data, ids):
    # The catalog has already checked the GXC1 event and payload bounds.
    tag, division, tracks, rate, count, size, reserved = HEADER.unpack_from(data)
    if tag != b"GXC1" or reserved:
        raise ValueError("expected unindexed chart")
    start = HEADER.size + count * EVENT.size
    events = memoryview(data)[HEADER.size:start]

    def text(offset):
        length, = unpack_from("<I", data, start + offset)
        return data[start + offset + 4:start + offset + 4 + length].rstrip(b"\0")

    names = {track: text(value) for _, _, track, status, meta, value in EVENT.iter_unpack(events)
             if status == 255 and meta == 3}
    timeline = bytearray()
    for sample, _, track, status, meta, value in EVENT.iter_unpack(events):
        if status == 255 and meta == 1:
            key = names.get(track), 0, text(value)
        elif status >> 4 == 9 and value >> 8:
            key = names.get(track), 1, bytes([value & 127])
        else:
            continue
        if key in ids:
            timeline.extend(pack("<II", sample, ids[key]))
    header = HEADER.pack(b"GXC2", division, tracks, rate, count, size, len(timeline) // 8)
    return header + timeline + data[HEADER.size:]


def bank(triggers, nodes, ids):
    groups = [(0, 0)] * len(ids)
    steps, overrides = bytearray(), bytearray()
    for trigger in triggers:
        i = ids[trigger.key()]
        if groups[i][1]:
            raise ValueError("duplicate venue trigger")
        groups[i] = (len(steps) // 184, len(trigger.steps))
        for step in trigger.steps:
            flags = int(step.camera is not None) | (int(step.lights is not None) << 1)
            if not flags and not step.visibility:
                raise ValueError("empty stage change")
            if not 0 <= step.fade <= 0xffffffff or (step.fade and step.lights is None):
                raise ValueError("invalid lighting duration")
            steps.extend(pack("<4I", flags, step.fade, len(overrides) // 8, len(step.visibility)))
            steps.extend(step.camera.encode(nodes) if step.camera else bytes(40))
            if step.lights is None:
                steps.extend(bytes(128))
            else:
                if len(step.lights) != 8 or any(len(v) != 4 or not all(map(isfinite, v))
                                                for v in step.lights):
                    raise ValueError("invalid cue lighting")
                steps.extend(pack("<32f", *(n for v in step.lights for n in v)))
            for node, showing in step.visibility:
                if node not in nodes or showing not in (-1, 0, 1):
                    raise ValueError("invalid visibility target")
                overrides.extend(pack("<Ii", nodes[node], showing))
    raw = bytearray(pack("<4s5I", b"GXQ1", 0, 0, len(groups), len(steps) // 184, len(overrides) // 8))
    for first, count in groups:
        raw.extend(pack("<III", first, count, 0))
    raw.extend(steps)
    raw.extend(overrides)
    pack_into("<I", raw, 4, len(raw))
    pack_into("<I", raw, 8, crc32(raw))
    return bytes(raw)
