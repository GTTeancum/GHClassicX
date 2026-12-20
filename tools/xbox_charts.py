"""Compile disc MIDI into sample-indexed Xbox event streams. Run with python -B."""

import hashlib
import json
import struct
from bisect import bisect_right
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


def gh1_cues(events, division):
    """Add GH1's implicit cues without losing the original venue messages.

    Follow src/gh1/songs.cpp: a song starts its crowd two measures in,
    and practice section one starts on the first gem's measure.
    """
    names = {track: payload.rstrip(b"\0") for _, track, status, meta, payload in events
             if status == 0xff and meta == 3}
    by_name = {name: track for track, name in names.items()}
    if b"T1 GEMS" not in by_name or b"EVENTS" not in by_name:
        return
    guitar, stage = by_name[b"T1 GEMS"], by_name[b"EVENTS"]
    texts = [(tick, payload.rstrip(b"\0 ")) for tick, track, status, meta, payload in events
             if track == stage and status == 0xff and meta == 1]
    first = next((tick for tick, track, status, _, payload in events
                  if track == guitar and status >> 4 == 9 and payload[1]
                  and 60 <= payload[0] <= 100), None)
    # (first measure index, first tick, length), accounting for signatures
    # that start between bar lines the same way as the GH1 conversion.
    spans = [(0, 0, division * 4)]
    for tick, track, status, meta, payload in events:
        if track or status != 0xff or meta != 0x58 or len(payload) < 2:
            continue
        size = division * 4 * payload[0] >> payload[1]
        if size:
            bar, start, width = spans[-1]
            elapsed = (tick - start) // width
            spans.append((bar + elapsed, start + elapsed * width, size))

    def cue(tick, token):
        return tick, stage, 0xff, 1, b"[" + token + b"]"

    if not any(name in (b"music_start", b"[music_start]") for _, name in texts):
        bar, start, width = next(span for span in reversed(spans) if span[0] <= 2)
        yield cue(start + (2 - bar) * width, b"music_start")
    if first is None or any(name.startswith(b"[section ") for _, name in texts):
        return
    stems = {b"verse": b"verse", b"chorus": b"chorus", b"solo": b"gtr_solo", b"bridge": b"bridge"}
    marks = [(tick, name) for tick, name in texts if name in stems]
    if not marks:
        return
    if first < marks[0][0]:
        _, start, width = next(span for span in reversed(spans) if span[1] <= first)
        intro = start + (first - start) // width * width
        if marks[0][0] - first > division:
            yield cue(intro, b"section intro")
        else:
            marks[0] = intro, marks[0][1]
    counts = {key: sum(name == key for _, name in marks) for key in stems}
    seen = dict.fromkeys(stems, 0)
    for tick, name in marks:
        seen[name] += 1
        label = stems[name]
        if name in (b"verse", b"chorus") or counts[name] > 1:
            label += b"_%d" % seen[name]
        yield cue(tick, b"section " + label)


def upcoming_drums(events, division, tracks):
    """Map BAND DRUMS cues to GH1's one-beat cymbal lead before tempo conversion."""
    names = {payload.rstrip(b"\0 "): track for _, track, status, meta, payload in events
             if status == 0xff and meta == 3}
    if b"GH1 UPCOMING" in names:
        return tracks
    source = names.get(b"BAND DRUMS")
    if source is None:
        return tracks
    extra = []
    for tick, track, status, meta, data in events:
        if track != source or status != 0xff or meta != 1:
            continue
        token = data.rstrip(b"\0 ")
        if token not in (b"[play]", b"[idle]"):
            continue
        pitch = 60 if token == b"[play]" else 61
        at = max(0, tick - division)
        extra.append((at, tracks, 0x90, 0, bytes((pitch, 100))))
        extra.append((at, tracks, 0x80, 0, bytes((pitch, 0))))
    if not extra:
        return tracks
    events.append((0, tracks, 0xff, 3, b"GH1 UPCOMING"))
    events.extend(extra)
    return tracks + 1


def gh1_stage(events, division, tracks):
    """Retarget GH1 actor cues while retaining the original source tracks."""
    ids = {payload.rstrip(b"\0 "): track for _, track, status, meta, payload in events
           if status == 0xff and meta == 3}
    if b"T1 GEMS" not in ids or b"EVENTS" not in ids:
        return tracks
    guitar, stage = ids[b"T1 GEMS"], ids[b"EVENTS"]
    extra = []
    for name in (b"BAND BASS", b"BAND DRUMS", b"BAND SINGER", b"BAND KEYS"):
        if name not in ids:
            ids[name] = tracks
            extra.append((0, tracks, 0xff, 3, name))
            tracks += 1
    actors = {b"gtr": guitar, b"guitar": guitar, b"bass": ids[b"BAND BASS"],
              b"drum": ids[b"BAND DRUMS"], b"sing": ids[b"BAND SINGER"], b"keys": ids[b"BAND KEYS"]}
    tempi = (b"double_tempo", b"half_tempo", b"normal_tempo")
    actions = {b"on": b"play", b"off": b"idle", b"double": b"double_tempo",
               **{name: name for name in tempi}}
    drums = {b"normal": b"allbeat", b"norm": b"allbeat", b"nomral": b"allbeat",
             b"allbeat": b"allbeat", b"half": b"half_time", b"double": b"double_time"}

    def text(tick, track, token):
        extra.append((tick, track, 0xff, 1, b"[" + token + b"]"))

    # Use integral microseconds multiplied by PPQ, including for leads
    # crossing a tempo boundary. Round to the nearest original MIDI tick.
    times, ticks, tempos = [0], [0], [500000]
    for tick, track, status, meta, data in events:
        if track == 0 and status == 0xff and meta == 0x51 and len(data) >= 3:
            times.append(times[-1] + (tick - ticks[-1]) * tempos[-1])
            ticks.append(tick)
            tempos.append(int.from_bytes(data[:3], "big") or tempos[-1])
        if track == ids.get(b"TRIGGERS") and status >> 4 in (8, 9) and data[0] in (60, 61):
            kick = data[0] == 60
            at = times[-1] + (tick - ticks[-1]) * tempos[-1]
            at = max(0, at - division * (90000 if kick else 50000))
            span = bisect_right(times, at) - 1
            earlier = ticks[span] + (at - times[span] + tempos[span] // 2) // tempos[span]
            target = actors[b"drum" if kick else b"bass"]
            extra.append((earlier, target, status, meta, bytes((36, data[1]))))
        if track == ids.get(b"ANIM") and status >> 4 in (8, 9) and 40 <= data[0] <= 59:
            extra.append((tick, guitar, status, meta, data))
        if status != 0xff or meta != 1:
            continue
        token = data.rstrip(b"\0 ")
        if track == ids.get(b"ANIM") and token.startswith(b"HandMap_"):
            text(tick, guitar, b"map " + token)
        if track != stage:
            continue
        if token in (b"verse", b"chorus", b"solo", b"end", b"music_start"):
            text(tick, stage, token)
        elif token in (b"wail_on", b"wail_off", b"solo_on", b"solo_off"):
            text(tick, guitar, token)
        elif token.startswith(b"StrumMap_"):
            text(tick, guitar, b"map " + token)
        else:
            who, _, action = token.partition(b"_")
            if who == b"crowd" and action in tempi:
                text(tick, stage, token)
            if who in actors:
                name = drums.get(action) if who == b"drum" else None
                name = name or actions.get(action)
                if name:
                    text(tick, actors[who], name)
    events.extend(extra)
    return tracks


def compile_chart(data, game=None):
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
    if game == "gh1":
        extra = list(gh1_cues(events, division))
        tracks = gh1_stage(events, division, tracks)
        events.extend(extra)
    original = tracks
    tracks = upcoming_drums(events, division, tracks)
    if tracks > 65535:
        raise ValueError("too many chart tracks after stage cue conversion")
    if game == "gh1" or original != tracks:
        events.sort(key=lambda e: (e[0], e[1]))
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


class Archive:
    """Look up source files by archive name, without extracting an ARK."""

    def __init__(self, volume):
        self.volume = volume
        files = {path.upper(): (size, start) for path, size, start in volume.files}
        size, start = files["GEN/MAIN.HDR"]
        ark = Ark(volume.read(start, 0, size))
        self.parts = [files[f"GEN/MAIN_{i}.ARK"] for i in range(len(ark.part_sizes))]
        if [size for size, _ in self.parts] != ark.part_sizes:
            raise ValueError("archive lengths disagree with header")
        self.entries = {}
        for path, size, expanded, part, offset in ark.entries:
            key = path.lower()
            if key in self.entries and self.entries[key] != (size, expanded, part, offset):
                raise ValueError(f"ambiguous archive path: {path}")
            self.entries[key] = size, expanded, part, offset

    def directory(self, path):
        from xbox_milo import directory
        return directory(self.read(path))

    def read(self, path):
        size, expanded, part, offset = self.entries[path.lower()]
        limit, start = self.parts[part]
        if offset + size > limit:
            raise ValueError(f"out of range: {path}")
        raw = self.volume.read(start, offset, size)
        if len(raw) != size:
            raise ValueError(f"short read: {path}")
        data = unpack(raw, size, expanded)
        if expanded and len(data) != expanded:
            raise ValueError(f"bad decoded length: {path}")
        return data


def charts(volume):
    archive = Archive(volume)
    for path in archive.entries:
        if path.endswith(".mid"):
            yield path, archive.read(path)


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
            blob = compile_chart(data, game)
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
