"""Resolve authored song metadata, compile charts and route Xbox audio."""

from io import BytesIO
from math import isfinite, pi, sin
from pathlib import Path
from tempfile import NamedTemporaryFile

from xbox_catalog import Song, chart_info, check_audio, identifier, private
from xbox_charts import Archive, compile_chart
from xbox_dtb import Config, field, value
from xbox_models import Models
from xbox_scenes import Cast
from xbox_vgs import Route, write_mogg, write_vgs


def routes(audio, game):
    pans, volumes = value(audio, "pans"), value(audio, "vols")
    if (not isinstance(pans, list) or not isinstance(volumes, list) or
            not pans or len(pans) != len(volumes)):
        raise ValueError("inconsistent channel mix")
    if game == "gh1":
        slip = value(audio, "slip_tracks")
        if not isinstance(slip, list) or not slip:
            raise ValueError("missing GH1 guitar channels")
        tracks = [["guitar", slip[0]]]
    else:
        tracks = value(audio, "tracks")
    if not isinstance(tracks, list):
        raise ValueError("invalid track list")
    assigned = {}
    for track in tracks:
        if not isinstance(track, list) or len(track) != 2:
            raise ValueError("invalid instrument assignment")
        name, indices = track
        if name not in ("guitar", "bass", "rhythm"):
            continue
        for index in indices if isinstance(indices, list) else [indices]:
            if type(index) is not int or not 0 <= index < len(pans) or index in assigned:
                raise ValueError(f"invalid or overlapping channel for {name}")
            assigned[index] = 1 if name == "guitar" else 2

    result = []
    for index, (pan, vol) in enumerate(zip(pans, volumes)):
        if (not all(isinstance(v, (int, float)) and isfinite(v) for v in (pan, vol))
                or not -1 <= pan <= 1):
            raise ValueError("invalid volume or pan")
        gain = max(0, vol) if game == "gh1" else 10 ** (vol / 20)
        # src/synth/module.cpp uses a 255-entry quarter-sine table.
        position = round(127 * pan)
        left = round(255 * sin((127 - position) * pi / 508)) / 255
        right = round(255 * sin((127 + position) * pi / 508)) / 255
        result.append(Route(assigned.get(index, 0), left * gain, right * gain))
    return result


def recording(read, game, audio, song_id, out, delay=0):
    mix = routes(audio, game)
    name = value(audio, "name")
    if game == "gh2x":
        write_mogg(out, song_id, read(name + ".mogg"), mix, delay)
    else:
        write_vgs(out, song_id, BytesIO(read(name + ".vgs")), mix, delay)
    out.seek(0)
    return check_audio(out, song_id)


def song_cast(entry, game, models=None):
    """Read a song's performers, with the release's own defaults for any left out."""
    quickplay = field(entry, "quickplay", False) or []
    outfit = value(quickplay, "character" if game == "gh1" else "character_outfit", "")
    guitar = value(quickplay, "guitar", "")
    if not isinstance(outfit, str) or not isinstance(guitar, str):
        raise ValueError("invalid quickplay character or guitar")
    if models and not outfit:
        outfit = models.boot_outfit()
    members = field(entry, "band", False)
    if models and members is None:
        return Cast(outfit, guitar, models.default_band())
    band = []
    for member in (members or [])[1:]:
        if game == "gh1":
            if not isinstance(member, list):
                raise ValueError("invalid GH1 band member")
            folder = value(field(member, "outfit"), "directory")
            if not isinstance(folder, str):
                raise ValueError("invalid GH1 band folder")
            member = folder.rstrip("/").rsplit("/", 1)[-1]
        if not isinstance(member, str) or not member:
            raise ValueError("invalid backing performer")
        band.append(member)
    return Cast(outfit, guitar, tuple(band))


def quickplay_venue(entry):
    quickplay = field(entry, "quickplay", False)
    venue = value(quickplay, "venue", "") if quickplay else ""
    if not isinstance(venue, str):
        raise ValueError("invalid quickplay venue")
    return venue


def preview_range(entry):
    preview = field(entry, "preview", False)
    if not preview:
        return 0, 0
    if len(preview) != 3 or any(type(ms) is not int for ms in preview[1:]):
        raise ValueError("expected preview start and end in milliseconds")
    _, first, limit = preview
    if not 0 <= first < limit <= 0xffffffff // 48:
        raise ValueError("invalid preview interval")
    return first * 48, limit * 48


class SongLibrary:
    def __init__(self, volume, game):
        if game not in ("gh1", "gh2", "gh80s", "gh2x"):
            raise ValueError("unknown song format")
        self.game = game
        self.archive = Archive(volume)
        self.models = Models(self.archive, game)
        self.config = Config(self.archive.read)
        # Preserve macro visibility across files in each release's load order.
        if game != "gh1":
            self.campaign = self.config.load("config/campaign.dta")
        self.entries = self.config.load("config/songs.dta")
        if game == "gh1":
            self.campaign = self.config.load("config/campaign.dta")
        self.store = self.config.load("config/store.dta")
        ui = "ghui" if game == "gh1" else "ui"
        self.locale = self.config.load(f"{ui}/eng/locale.dta")

    def compile(self, symbol, destination, price=0, delay=0):
        """Write inputs for xbox_catalog.build, validating each before publication."""
        entry = field(self.entries, symbol)
        solo = field(entry, "song")
        coop = field(entry, "song_coop", False)
        versus = field(entry, "song_vs", False)
        midi = value(entry if self.game == "gh1" else solo, "midi_file")
        coop_midi = value(coop, "midi_file", midi) if coop else midi
        versus_midi = value(versus, "midi_file", midi) if versus else midi
        key = identifier(self.game, symbol)
        cast = song_cast(entry, self.game, self.models)
        try:
            self.models.check(cast)
        except ValueError as error:
            raise ValueError(f"cannot cast {self.game}/{symbol}: {error}") from error
        folder = private(destination)
        folder.mkdir(parents=True, exist_ok=True)
        base = folder / f"{key:016x}"
        song = Song(self.game, symbol, value(entry, "name"), value(entry, "artist", ""),
                    base.with_suffix(".gxc"), base.with_suffix(".gxa"),
                    base.with_suffix(".coop.gxa") if coop else None, price,
                    value(entry, "hopo_threshold", 170),
                    base.with_suffix(".coop.gxc") if coop_midi != midi else None,
                    base.with_suffix(".vs.gxa") if versus else None,
                    base.with_suffix(".vs.gxc") if versus_midi != midi else None,
                    preview_range(entry), quickplay_venue(entry), cast)
        pending = []
        def staged(path):
            out = NamedTemporaryFile(dir=folder, delete=False)
            pending.append((Path(out.name), path))
            return out

        try:
            for path, source in ((song.chart, midi), (song.coop_chart, coop_midi),
                                 (song.versus_chart, versus_midi)):
                if path is not None:
                    chart = compile_chart(self.archive.read(source), self.game)
                    lanes, *_ = chart_info(chart)
                    if source == coop_midi:
                        coop_lanes = lanes
                    with staged(path) as out:
                        if out.write(chart) != len(chart):
                            raise OSError("short chart write")
            for path, audio in ((song.solo, solo), (song.coop, coop), (song.versus, versus)):
                if path is not None:
                    with staged(path) as out:
                        voices, _ = recording(self.archive.read, self.game, audio, key, out, delay)
                        if coop_lanes & 0xff00 and path == (song.coop or song.solo) and voices != 3:
                            raise ValueError(f"missing co-op stem for {symbol}")
            for temp, path in pending:
                temp.replace(path)
        finally:
            for temp, _ in pending:
                temp.unlink(missing_ok=True)
        return song
