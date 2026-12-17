"""Compile disc MIDI into sample-indexed Xbox event streams. Run with python -B."""

import hashlib
import json
import struct
from contextlib import closing
from pathlib import Path

from inventory import Ark, open_volume, release_of, unpack


PRIVATE = Path(__file__).resolve().parents[1] / "!ignore_Assets_and_Testing"
RATE = 48000
HEADER = struct.Struct("<4sHHIIII")
EVENT = struct.Struct("<IIHBBI")


class Reader:
    def __init__(self, data):
        self.data = data
        self.pos = 0

    def take(self, count):
        end = self.pos + count
        if end > len(self.data):
            raise ValueError("truncated MIDI")
        block = self.data[self.pos:end]
        self.pos = end
        return block

    def byte(self):
        return self.take(1)[0]

    def delta(self):
        value = 0
        for _ in range(4):
            b = self.byte()
            value = (value << 7) | (b & 127)
            if b < 128:
                return value
        raise ValueError("invalid MIDI variable-length integer")


def track_events(data, index):
    reader = Reader(data)
    tick = running = 0
    while reader.pos < len(data):
        tick += reader.delta()
        status = reader.byte()
        if status in (0xff, 0xf0, 0xf7):
            meta = reader.byte() if status == 0xff else 0
            payload = reader.take(reader.delta())
        else:
            if status < 128:
                reader.pos -= 1
                status = running
            if not 0x80 <= status < 0xf0:
                raise ValueError("invalid MIDI channel status")
            running = status
            meta = 0
            payload = reader.take(1 if 0xc0 <= status < 0xe0 else 2)
            if max(payload) > 127:
                raise ValueError("invalid MIDI channel data")
        yield tick, index, status, meta, payload


def compile_chart(data):
    reader = Reader(data)
    magic, size, fmt, tracks, division = struct.unpack(">4sIHHH", reader.take(14))
    if (magic != b"MThd" or size != 6 or fmt not in (0, 1) or
            not tracks or (fmt == 0 and tracks != 1) or not 0 < division < 32768):
        raise ValueError("unsupported MIDI header")
    events = []
    for index in range(tracks):
        if reader.take(4) != b"MTrk":
            raise ValueError("missing track")
        chunk = reader.take(int.from_bytes(reader.take(4), "big"))
        events.extend(track_events(chunk, index))
    # Stable ties preserve source track and event order. Match formats/midi.cpp
    # by taking tempo from track zero, starting at 120 beats/minute.
    events.sort(key=lambda e: e[0])
    tempo = 500000
    previous = elapsed = 0
    denominator = division * 1000000
    records = bytearray()
    pool = bytearray()
    offsets = {}
    for tick, track, status, meta, payload in events:
        elapsed += (tick - previous) * tempo
        previous = tick
        sample = (elapsed * RATE + denominator // 2) // denominator
        if track == 0 and status == 0xff and meta == 0x51 and len(payload) >= 3:
            tempo = int.from_bytes(payload[:3], "big") or tempo
        if status < 0xf0:
            value = int.from_bytes(payload, "little")
        else:
            if payload not in offsets:
                offsets[payload] = len(pool)
                pool.extend(struct.pack("<I", len(payload)))
                pool.extend(payload)
            value = offsets[payload]
        records.extend(EVENT.pack(sample, tick, track, status, meta, value))
    return HEADER.pack(b"GXC1", division, tracks, RATE, len(events), len(pool), 0) + records + pool


def charts(volume):
    files = {path.upper(): (size, start) for path, size, start in volume.files}
    size, start = files["GEN/MAIN.HDR"]
    ark = Ark(volume.read(start, 0, size))
    parts = [files[f"GEN/MAIN_{i}.ARK"] for i in range(len(ark.part_sizes))]
    if [size for size, _ in parts] != ark.part_sizes:
        raise ValueError("archive lengths disagree with header")
    for path, size, expanded, part, offset in ark.entries:
        if not path.lower().endswith(".mid"):
            continue
        limit, start = parts[part]
        if offset + size > limit:
            raise ValueError(f"out of range: {path}")
        raw = volume.read(start, offset, size)
        if len(raw) != size:
            raise ValueError(f"short read: {path}")
        data = unpack(raw, size, expanded)
        if expanded and len(data) != expanded:
            raise ValueError(f"bad decoded length: {path}")
        yield path, data


def install(image):
    with closing(open_volume(image)) as volume:
        release = release_of(volume.serial)
        if not release or release["game"] not in ("gh1", "gh2", "gh80s", "gh2x"):
            return
        game = release["game"]
        output = PRIVATE / "charts" / game / volume.serial
        output.mkdir(parents=True, exist_ok=True)
        entries = {}
        for path, data in charts(volume):
            key = path.lower()
            if key in entries:
                raise ValueError(f"duplicate chart: {path}")
            blob = compile_chart(data)
            digest = hashlib.sha256(blob).hexdigest()
            name = digest[:32] + ".gxc"
            destination = output / name
            if destination.exists():
                if destination.read_bytes() != blob:
                    raise ValueError(f"chart content mismatch: {name}")
            else:
                temp = destination.with_suffix(".tmp")
                temp.write_bytes(blob)
                temp.replace(destination)
            entries[key] = dict(file=name, sha256=digest, size=len(blob))
        if not entries:
            raise ValueError("release has no charts")
        manifest = output / "index.tmp"
        manifest.write_text(json.dumps(entries, sort_keys=True, indent=2), encoding="utf-8")
        manifest.replace(output / "index.json")
        print(game, volume.serial, len(entries), "charts, peak bytes", max(e["size"] for e in entries.values()))


if __name__ == "__main__":
    for source in sorted(PRIVATE.glob("*.iso")):
        install(source)
