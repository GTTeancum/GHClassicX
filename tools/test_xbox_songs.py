"""Synthetic installer inputs only. No source images or staging files."""

from io import BytesIO
from struct import pack, unpack_from
from unittest import TestCase, main
from unittest.mock import patch

import numpy as np
import soundfile as sf

from xbox_audio import ALIGN, FRAMES, Stem, write_song
from xbox_catalog import Song, TRACK, arrangements, identifier
from xbox_charts import compile_chart
from xbox_cues import Switch, venue_script, venue_triggers
from xbox_dtb import Config, field
from xbox_songs import preview_range, quickplay_venue, recording, routes, song_cast
from xbox_scenes import Cast


def binary(nodes):
    def encode(node):
        if isinstance(node, list):
            return pack("<I", 16) + body(node)
        if isinstance(node, int):
            return pack("<Ii", 0, node)
        if isinstance(node, float):
            return pack("<If", 1, node)
        kind, text = node if isinstance(node, tuple) else (5, node)
        if kind == 0x11:
            return pack("<I", kind) + body(text)
        if kind in (8, 9):
            return pack("<II", kind, 0)
        return pack("<II", kind, len(text)) + text.encode("ascii")

    def body(items):
        return pack("<HI", len(items), 0) + b"".join(map(encode, items))

    return b"\x01" + body(nodes)


class SongTest(TestCase):
    def test_song_cast(self):
        entry = [["quickplay", ["character", "long_hair"], ["guitar", "body"]],
                 ["band", ["singer", ["outfit", ["directory", "charsys/vocals"]]],
                          ["drummer", ["outfit", ["directory", "charsys/kit/"]]]]]
        expected = Cast("long_hair", "body", ("vocals", "kit"))
        self.assertEqual(song_cast(entry, "gh1"), expected)
        entry[0][1][0] = "character_outfit"
        entry[1] = ["band", "vocals", "kit"]
        for game in ("gh2", "gh80s", "gh2x"):
            self.assertEqual(song_cast(entry, game), expected)
        self.assertEqual(song_cast([], "gh2"), Cast())
        with self.assertRaisesRegex(ValueError, "performer"):
            song_cast([["band", 2]], "gh2")

    def test_quickplay_venue(self):
        self.assertEqual(quickplay_venue([["quickplay", ["venue", "club"]]]), "club")
        self.assertEqual(quickplay_venue([]), "")
        with self.assertRaisesRegex(ValueError, "quickplay venue"):
            quickplay_venue([["quickplay", ["venue", 1]]])

    def test_typed_venue_include(self):
        files = {
            "venues/test/gen/values.dtb": binary([(0x20, "END_FRAME"), [480]]),
            "venues/test/gen/test.dtb": binary([
                (0x21, "values.dta"),
                (0x11, ["arena", "add_handlers", ["verse",
                        (0x11, ["arena", "switch_anim", "beam", ["loop", 0, "END_FRAME"]])]])])
        }
        script = venue_script(files.__getitem__, "test")
        trigger, = venue_triggers(script, {("EVENTS", "[verse]"): "verse"},
                                  {b"beam": (b"light",)})
        self.assertEqual(trigger.steps[0].animations, (Switch(b"light", 0, 480, loop=True),))

    def test_preview(self):
        self.assertEqual(preview_range([]), (0, 0))
        self.assertEqual(preview_range([["preview", 101, 201]]), (4848, 9648))
        for pair in ((-1, 100), (10, 10), (20, 10), (1, 2**32), (0, 1.5), (0,)):
            with self.assertRaises(ValueError):
                preview_range([["preview", *pair]])

    def test_arrangements(self):
        class File:
            def __init__(self, data):
                self.data = data

            def read_bytes(self):
                return self.data

            def open(self, mode):
                return BytesIO(self.data)

        class Pack:
            def __init__(self):
                self.items = []

            def add(self, kind, source):
                source.seek(0)
                data = source.read()
                self.items.append((kind, data))
                return 0, len(self.items) * ALIGN, len(data), 0

        def chart(*parts):
            tracks = []
            for name in (*parts, b"EVENTS"):
                data = b"\x00\xff\x03" + bytes([len(name)]) + name
                data += (b"\x60\xff\x01\x05[end]" if name == b"EVENTS" else
                         b"\x00\x90\x3c\x64\x30\x80\x3c\x00")
                data += b"\x00\xff\x2f\x00"
                tracks.append(pack(">4sI", b"MTrk", len(data)) + data)
            return File(compile_chart(pack(">4sIHHH", b"MThd", 6, 1, len(tracks), 96)
                                      + b"".join(tracks)))

        def audio(count, level):
            output = BytesIO()
            stem = Stem(BytesIO(bytes([level]) * 4), 1)
            write_song(output, identifier("gh2", "sample"), *([stem] * count))
            return File(output.getvalue())

        song = Song("gh2", "sample", "Sample", "", chart(b"PART GUITAR"), audio(2, 1),
                    coop=audio(3, 2), coop_chart=chart(b"PART GUITAR COOP", b"PART BASS"),
                    versus=audio(2, 3))
        with patch("xbox_catalog.private", lambda path: path):
            packs = Pack()
            fields, _, _ = arrangements(song, packs, {})
            self.assertEqual(len(TRACK.pack(1, 2, 3, 0, 170, 0, 0, *fields)), 136)
            self.assertEqual(fields[::9], [1, 0x1010, 1])
            self.assertEqual(fields[2::9], [ALIGN, 3 * ALIGN, ALIGN])
            self.assertEqual(fields[6::9], [2 * ALIGN, 4 * ALIGN, 5 * ALIGN])
            shared = Song("gh2", "sample", "Sample", "", song.coop_chart, song.solo,
                          coop=song.coop)
            fields, _, _ = arrangements(shared, Pack(), {})
            self.assertEqual(fields[::9], [0x10, 0x1010, 0x10])
            with self.assertRaisesRegex(ValueError, "missing second instrument"):
                arrangements(Song("gh2", "sample", "Sample", "", song.coop_chart, song.solo),
                             Pack(), {})
            fallback = Song("gh2", "sample", "Sample", "", song.chart, song.solo)
            packs = Pack()
            fields, peak, placements = arrangements(fallback, packs, {})
            self.assertEqual(len(packs.items), 2)
            self.assertEqual(fields, fields[:9] * 3)
            # One half-beat task, shared across the three arrangements.
            delayed = {(b"PART GUITAR", 1, bytes([60]), 240, 1, 0): 0}
            scheduled = Pack()
            _, expanded, items = arrangements(fallback, scheduled, {}, delayed)
            self.assertEqual((expanded, items), (peak + 32, placements))
            self.assertEqual(len(scheduled.items), 2)
            self.assertEqual(len(scheduled.items[0][1]), len(packs.items[0][1]) + 32)
            invalid = Song("gh2", "sample", "Sample", "", song.chart, song.solo, preview=(0, 2))
            with self.assertRaisesRegex(ValueError, "preview outside"):
                arrangements(invalid, Pack(), {})

    def test_gh1(self):
        files = {
            "config/gen/songs.dtb": binary([(0x20, "PAIR"), [[2, 3]], (0x21, "more.dta")]),
            "config/gen/more.dtb": binary([
                (7, "PAIR"), ["example", ["song", ["name", "demo"],
                                          ["slip_tracks", ["PAIR"]], ["tracks", 1],
                                          ["pans", [-1, 1, -1, 1]], ["vols", [1, 1, 0.5, 1]]]],
                (8, ""), ["other"], (9, "")]),
            "demo.vgs": (pack("<4sI", b"VgS!", 2) + pack("<II", 48000, 1) * 4).ljust(128, b"\0")
                        + b"".join(bytes([8, 128 + i]) + bytes([(i + 1) * 17]) * 14 for i in range(4)),
        }
        entries = Config(files.__getitem__).load("config/songs.dta")
        self.assertEqual(len(entries), 1)
        audio = field(field(entries, "example"), "song")
        out = BytesIO()
        self.assertEqual(recording(files.__getitem__, "gh1", audio, 99, out), (2, 28))
        self.assertEqual(unpack_from("<hh", out.getvalue(), ALIGN), (16, 32))
        self.assertEqual(unpack_from("<hh", out.getvalue(), ALIGN + FRAMES * 4), (24, 64))

    def test_gh2(self):
        audio = ["song", ["tracks", [["guitar", [2, 3]], ["rhythm", 4]]],
                 ["vols", [0, 0, -6, 0, 0]], ["pans", [-1, 1, -1, 1, 0]]]
        mix = routes(audio, "gh2")
        self.assertEqual([r.voice for r in mix], [0, 0, 1, 1, 2])
        self.assertAlmostEqual(mix[2].left, 0.50118723)
        self.assertEqual(mix[4].right, 180 / 255)
        audio[1][1][1][1] = 3
        with self.assertRaises(ValueError):
            routes(audio, "gh80s")

    def test_mogg(self):
        audio = ["song_coop", ["name", "alternate"],
                 ["tracks", [["guitar", [2, 3]], ["bass", [4, 5]]]],
                 ["vols", [0] * 6], ["pans", [-1, 1] * 3]]
        ogg = BytesIO()
        t = np.arange(FRAMES)[:, None] / 48000
        # The six-channel Vorbis encoder low-passes its final (LFE) input.
        frequencies = np.array([375, 750, 1125, 1500, 1875, 93.75])
        sf.write(ogg, 0.25 * np.sin(2 * np.pi * t * frequencies), 48000,
                 format="OGG", subtype="VORBIS")
        files = {"alternate.mogg": pack("<II", 10, 16) + bytes(8) + ogg.getvalue()}
        out = BytesIO()
        self.assertEqual(recording(files.__getitem__, "gh2x", audio, 777, out), (3, FRAMES))
        planes = np.frombuffer(out.getvalue(), dtype="<i2", offset=ALIGN).reshape(3, FRAMES, 2)
        peaks = np.abs(np.fft.rfft(planes, axis=1)).argmax(axis=1)
        self.assertTrue((planes.std(axis=1) > 3000).all())
        np.testing.assert_array_equal(peaks.ravel(), frequencies * FRAMES // 48000)
        files["alternate.mogg"] = pack("<II", 11, 8) + ogg.getvalue()
        with self.assertRaises(ValueError):
            recording(files.__getitem__, "gh2x", audio, 777, BytesIO())

    def test_include_cycle(self):
        with self.assertRaisesRegex(ValueError, "include chain"):
            Config(lambda _: binary([(0x21, "a.dta")])).load("config/a.dta")


if __name__ == "__main__":
    main()
