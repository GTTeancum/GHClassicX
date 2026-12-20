"""Build the resident Xbox setlist and aligned song packs from converted inputs."""

from dataclasses import dataclass
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from struct import Struct, pack, pack_into, unpack_from
from zlib import crc32

from xbox_audio import ALIGN, FRAMES, HEADER as AUDIO
from xbox_charts import HEADER as CHART, EVENT, PRIVATE
from xbox_scenes import Cast, Scenes
from xbox_cues import cue_ids, index_chart


LIMIT = 0x7fffffff
HEADER = Struct("<4s7I")
TRACK = Struct("<34I")
GAME = Struct("<34I")
VENUE = Struct("<6H4I")
PARTS = {b"PART GUITAR": 0, b"T1 GEMS": 0, b"PART GUITAR COOP": 1,
         b"PART RHYTHM": 2, b"PART BASS": 3}


def identifier(namespace, symbol, size=8):
    """Use the same ID when writing GXA1 and GXL3, independent of pack order."""
    if not namespace or not symbol or "\0" in namespace + symbol:
        raise ValueError("empty or ambiguous song identity")
    key = (namespace.casefold() + "\0" + symbol.casefold()).encode("utf-8")
    value = int.from_bytes(sha256(key).digest()[:size], "little")
    if not value:
        raise ValueError("reserved ID")
    return value


@dataclass(frozen=True)
class Song:
    namespace: str
    symbol: str
    title: str
    artist: str
    chart: Path
    solo: Path
    coop: Path | None = None
    price: int = 0
    hopo: int = 170
    coop_chart: Path | None = None
    versus: Path | None = None
    versus_chart: Path | None = None
    preview: tuple[int, int] = (0, 0)  # 48 kHz source frames, exclusive end
    quickplay_venue: str = ""
    cast: Cast = Cast()

    @property
    def id(self):
        return identifier(self.namespace, self.symbol)


@dataclass(frozen=True)
class Tier:
    title: str
    songs: tuple[Song, ...]
    required: tuple
    awards: tuple
    venue: str = ""


@dataclass(frozen=True)
class Campaign:
    game: str
    title: str
    tiers: tuple[Tier, ...]
    playable: tuple
    encores: bool
    starting: int
    stars: tuple
    store: tuple[Song, ...] = ()
    extras: tuple[Song, ...] = ()


def private(path):
    root = PRIVATE.resolve()
    path = Path(path).resolve()
    if root != PRIVATE or root not in path.parents:
        raise ValueError("pack inputs and staging must stay in the private repository directory")
    return path


def chart_info(data):
    tag, division, tracks, rate, count, size, reserved = CHART.unpack_from(data)
    base = CHART.size + count * EVENT.size
    if (tag != b"GXC1" or not 0 < division < 32768 or not tracks or rate != 48000
            or not count or reserved or base + size != len(data)):
        raise ValueError("invalid chart")
    names, masks, chords, heads = {}, {}, {}, {}
    last_tick = last_sample = sections = end = beats = 0
    next_beat, step = 0, division * 256
    for sample, tick, track, status, meta, value in EVENT.iter_unpack(memoryview(data)[CHART.size:base]):
        if track >= tracks or tick < last_tick or sample < last_sample or status < 128:
            raise ValueError("invalid chart event")
        last_tick, last_sample = tick, sample
        if status >= 240:
            if status not in (240, 247, 255) or value + 4 > size:
                raise ValueError("invalid event payload")
            n, = unpack_from("<I", data, base + value)
            if value + 4 + n > size:
                raise ValueError("truncated payload")
            payload = data[base + value + 4:base + value + 4 + n]
            if status != 255:
                continue
            if meta == 3:
                names[track] = payload.rstrip(b"\0")
            if meta == 1 and names.get(track) == b"EVENTS":
                text = payload.rstrip(b"\0")
                if text in (b"end", b"[end]") and not end:
                    end = sample
                    beats += max(0, (tick * 256 - next_beat + step - 1) // step)
                elif text.startswith(b"[section ") and not end:
                    sections += 1
            if not end and track == 0 and meta == 88 and n >= 2 and payload[0] and payload[1] <= 8:
                beats += max(0, (tick * 256 - next_beat + step - 1) // step)
                step = (division * 1024) >> payload[1]
                next_beat = tick * 256
        elif meta or value & 0xffff8080:
            raise ValueError("invalid MIDI channel data")
        elif status >> 4 == 9 and value >> 8:
            difficulty, fret = divmod((value & 127) - 60, 12)
            if 0 <= difficulty < 4 and fret < 5:
                masks[track] = masks.get(track, 0) | (1 << difficulty)
                chords.setdefault((track, difficulty), set()).add(tick)
                heads[track, difficulty] = heads.get((track, difficulty), 0) + 1
    lanes = largest = frets = 0
    used = set()
    for track, name in names.items():
        if name in PARTS:
            if PARTS[name] in used:
                raise ValueError("ambiguous instrument track")
            used.add(PARTS[name])
            lanes |= masks.get(track, 0) << (4 * PARTS[name])
            for d in range(4):
                largest = max(largest, len(chords.get((track, d), ())))
                frets = max(frets, heads.get((track, d), 0))
    if not lanes or not end:
        raise ValueError("chart lacks playable notes or an end marker")
    # Two independently interpreted lanes and their hit bitsets, even if
    # both players choose the densest part. Mirrors Set::index on i386.
    peak = ((len(data) + 3) & ~3) + sections * 12 + beats * 8 + 2 * (24 * largest + (largest + 7) // 8)
    # A single list is recycled for each board and HUD. Count every
    # head and potential tail even on a chart with very dense chords.
    return lanes, end, peak, max(32, beats + 2 * frets + 11)


def check_audio(f, song):
    head = f.read(AUDIO.size)
    tag, index, rate, stride, frames, voices, blocks, crc, key = AUDIO.unpack(head)
    need = (AUDIO.size + 4 * blocks + ALIGN - 1) // ALIGN * ALIGN
    if (tag != b"GXA1" or key != song or rate != 48000 or stride != FRAMES or
            not frames or voices not in (2, 3) or blocks != (frames + FRAMES - 1) // FRAMES
            or index != need or index > 131072):
        raise ValueError("incompatible audio extent")
    table = bytearray(head + f.read(index - len(head)))
    pack_into("<I", table, 28, 0)
    if len(table) != index or crc32(table) != crc:
        raise ValueError("invalid audio index")
    length = stride * voices * 4
    for block in range(blocks):
        data = f.read(length)
        if len(data) != length or crc32(data) != unpack_from("<I", table, AUDIO.size + 4 * block)[0]:
            raise ValueError("damaged audio block")
    if f.read(1):
        raise ValueError("trailing audio data")
    return voices, frames


class Packs:
    def __init__(self, folder):
        self.folder = folder
        self.sizes = []
        self.chunks = {}

    def path(self, index):
        return self.folder / f"{index:08d}.GXP"

    def add(self, kind, source):
        source.seek(0)
        digest = sha256()
        size = crc = 0
        while data := source.read(1 << 20):
            digest.update(data)
            crc = crc32(data, crc)
            size += len(data)
        if not 0 < size <= LIMIT:
            raise ValueError("invalid extent size")
        key = kind, digest.digest()
        if key in self.chunks:
            return self.chunks[key]
        at = (self.sizes[-1] + ALIGN - 1) // ALIGN * ALIGN if self.sizes else 0
        if not self.sizes or at + size > LIMIT:
            self.sizes.append(0)
            at = 0
        i = len(self.sizes) - 1
        source.seek(0)
        with self.path(i).open("ab") as out:
            if out.tell() != self.sizes[i]:
                raise ValueError("unexpected pack size")
            out.write(bytes(at - self.sizes[i]))
            while data := source.read(1 << 20):
                if out.write(data) != len(data):
                    raise OSError("short pack write")
            if out.tell() != at + size:
                raise ValueError("input changed during packing")
        self.sizes[i] = at + size
        self.chunks[key] = i, at, size, crc
        return self.chunks[key]

    def verify(self):
        for (_, expected), (i, at, size, _) in self.chunks.items():
            digest = sha256()
            with self.path(i).open("rb") as f:
                f.seek(at)
                while size:
                    data = f.read(min(size, 1 << 20))
                    if not data:
                        raise ValueError("short pack read")
                    digest.update(data)
                    size -= len(data)
            if digest.digest() != expected:
                raise ValueError("pack verification failed")


def arrangements(song, packs, audio_tails, triggers=None):
    charts, recordings = {}, {}
    fields = []
    for i, (chart, audio) in enumerate(((song.chart, song.solo),
                                        (song.coop_chart or song.chart, song.coop or song.solo),
                                        (song.versus_chart or song.chart, song.versus or song.solo))):
        if chart not in charts:
            data = private(chart).read_bytes()
            lanes, end, peak, items = chart_info(data)
            indexed = index_chart(data, triggers or {}, extra_bytes=(2 << 20) - peak)
            charts[chart] = (lanes, end, peak + len(indexed) - len(data), items,
                             packs.add("GXC3", BytesIO(indexed)))
        lanes, end, _, _, source = charts[chart]
        if audio not in recordings:
            with private(audio).open("rb") as f:
                recordings[audio] = (*check_audio(f, song.id), packs.add("GXA1", f))
        voices, frames, stream = recordings[audio]
        if i == 0 and song.preview != (0, 0):
            first, limit = song.preview
            if not 0 <= first < limit <= frames:
                raise ValueError(f"preview outside main recording for {song.symbol}")
        if lanes & 0xff00 and voices != 3:
            # A shared chart may include rhythm/bass for the co-op recording
            # even when solo and versus have only backing and guitar.
            lanes &= 0xff
            if i == 1 or not lanes:
                raise ValueError(f"missing second instrument for {song.symbol}")
        if frames < end:
            audio_tails[f"{song.id:016x}.{i}"] = end - frames
        fields.extend((lanes, *source, *stream))
    return fields, max(c[2] for c in charts.values()), max(c[3] for c in charts.values())


def executable():
    """Bind the installation to the current build.ps1 source fingerprint."""
    root = Path(__file__).resolve().parents[1]
    image = root / "build/xbox/default.xbe"
    if image.resolve() != image or not image.is_file():
        raise ValueError("expected a local Xbox build from xbox/build.ps1")
    data = image.read_bytes()
    if len(data) < 376 or data[:4] != b"XBEH":
        raise ValueError("invalid Xbox executable")
    base, headers, size = unpack_from("<III", data, 0x104)
    count, address = unpack_from("<II", data, 0x11c)
    table = address - base
    if (base != 65536 or not count or not 376 <= table < table + count * 56 <= headers <= len(data)
            or not headers < size <= 6 * 1024 * 1024):
        raise ValueError("invalid Xbox executable layout or size")
    for i in range(count):
        offset, length = unpack_from("<II", data, table + i * 56 + 12)
        if length and (offset < headers or offset + length > len(data)):
            raise ValueError("truncated Xbox executable section")
    digest = sha256()
    for source in sorted((root / "xbox").iterdir(), key=lambda p: p.name.lower()):
        if source.is_file() and not source.name.startswith("."):
            digest.update(source.name.encode("utf-8"))
            digest.update(sha256(source.read_bytes()).hexdigest().upper().encode("ascii"))
    version = digest.hexdigest()[:16].upper()
    if version.encode("ascii") not in data or b"GXL3" not in data:
        raise ValueError("rebuild default.xbe with xbox/build.ps1 before installation")
    return version, data


def build(campaigns, destination, scenes, flow):
    """Publish a new song library under the private folder. Never replace an install."""
    if not 1 <= len(campaigns) <= 4:
        raise ValueError("expected one to four campaigns")
    version, xbe = executable()
    scenes = tuple(scenes)
    triggers = cue_ids(scenes)
    destination = private(destination)
    if destination.exists():
        raise FileExistsError(destination)
    stage = private(destination.with_name(destination.name + ".partial"))
    stage.mkdir(parents=True, exist_ok=False)
    packs = Packs(stage)
    ids, games, tracks, venues, labels = (bytearray() for _ in range(5))
    pool = bytearray(b"\0")
    offsets, seen, game_ids = {}, set(), set()
    peak = history = placements = rows = 0
    audio_tails = {}

    def text(value):
        if not value or "\0" in value:
            raise ValueError("invalid catalog string")
        if value not in offsets:
            offsets[value] = len(pool)
            pool.extend(value.encode("utf-8") + b"\0")
        return offsets[value]

    for game in campaigns:
        key = identifier("campaign", game.game, 4)
        if key in game_ids:
            raise ValueError("duplicate campaign")
        game_ids.add(key)
        if (len(game.playable) != 4 or any(not 1 <= n <= len(game.tiers) for n in game.playable)
                or len(game.stars) != 4 or any(len(row) != 5 for row in game.stars)
                or game.encores not in (False, True)):
            raise ValueError("invalid career settings")
        first = len(venues) // VENUE.size
        order = []
        for i, tier in enumerate(game.tiers):
            if (not tier.songs or len(tier.required) != 4 or len(tier.awards) != 4
                    or any(i < game.playable[d] and not 1 <= n <= len(tier.songs)
                           for d, n in enumerate(tier.required))):
                raise ValueError("invalid venue requirements")
            venues.extend(VENUE.pack(len(order), len(tier.songs), *tier.required, *tier.awards))
            labels.extend(pack("<I", text(tier.title)))
            order.extend(tier.songs)
        career = len(order)
        bonus = len(game.store)
        order.extend(game.store)
        order.extend(game.extras)
        if len(order) > 65535:
            raise ValueError("setlist exceeds row limit")
        rows = max(rows, len(order))
        history += 16 * (career * 9 + len(game.tiers) + (bonus + 7) // 8)
        games.extend(GAME.pack(key, text(game.title), len(ids) // 8, len(order), career, bonus,
                               first, len(game.tiers), int(game.encores), game.starting,
                               *game.playable, *(n for row in game.stars for n in row)))
        for i, song in enumerate(order):
            if song.id in seen or (song.price and not career <= i < career + bonus):
                raise ValueError(f"duplicate identity or invalid price for {song.symbol}")
            seen.add(song.id)
            ids.extend(pack("<Q", song.id))
            variants, resident, items = arrangements(song, packs, audio_tails, triggers)
            peak = max(peak, resident)
            placements = max(placements, items)
            tracks.extend(TRACK.pack(text(song.symbol), text(song.title),
                                     text(song.artist) if song.artist else 0, song.price,
                                     song.hopo, *song.preview, *variants))
    longest = max(len(value.encode("utf-8")) for value in offsets)
    directory = Scenes(packs, scenes, game_ids, longest, placements)
    raw = bytearray(HEADER.size)
    for table in (ids, games, tracks, venues, labels):
        raw.extend(table)
    for size in packs.sizes:
        raw.extend(pack("<I", size))
    raw.extend(pool)
    HEADER.pack_into(raw, 0, b"GXL3", len(raw), len(campaigns), len(seen), len(labels) // 4,
                     len(packs.sizes), len(pool), 0)
    fingerprint = crc32(raw)
    pack_into("<I", raw, 28, fingerprint)
    navigation = flow.compile(directory, campaigns, seen, fingerprint)
    ui = stage / "00000000.GXU"
    ui.write_bytes(navigation)
    if ui.read_bytes() != navigation:
        raise ValueError("frontend readback failed")
    gameplay = ((len(raw) + 7) & ~7) + 8 * rows + ((history + 7) & ~7) + len(navigation) + peak
    residency = directory.publish(stage, fingerprint, gameplay)
    index = stage / "00000000.GXL"
    index.write_bytes(raw)
    if index.read_bytes() != raw:
        raise ValueError("catalog verification failed")
    packs.verify()
    image = stage / "default.xbe"
    if image.write_bytes(xbe) != len(xbe) or image.read_bytes() != xbe:
        raise ValueError("Xbox executable readback failed")
    stage.rename(destination)
    return dict(build=version, xbe_sha256=sha256(xbe).hexdigest(),
                catalog_bytes=len(raw), history_bytes=history, chart_peak_bytes=peak, flow_bytes=len(navigation),
                stream_bytes=131072 + 8 * FRAMES * 3 * 4, packs=packs.sizes,
                songs=len(seen), silent_tail_samples=audio_tails, residency=residency)
