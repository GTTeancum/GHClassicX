"""Synthetic MIDI and venue assignments, all in memory."""

from struct import pack, unpack_from
from types import SimpleNamespace
from unittest import TestCase, main
from zlib import crc32

from xbox_charts import compile_chart
from xbox_cues import Change, Trigger, bank, cue_ids, index_chart
from xbox_highway import CameraBox


def midi():
    def track(name, events):
        data = b"\0\xff\x03" + bytes([len(name)]) + name + events + b"\0\xff\x2f\0"
        return pack(">4sI", b"MTrk", len(data)) + data

    return (pack(">4sIHHH", b"MThd", 6, 1, 4, 96)
            + track(b"TEMPO", b"\x60\xff\x51\x03\x03\xd0\x90")
            + track(b"EVENTS", b"\x60\xff\x01\x07[verse]")
            + track(b"TRIGGERS", b"\x60\x90\x30\x64\x30\x30\0\x30\x30\x64")
            + track(b"OTHER", b"\0\x90\x30\x64"))


class VenueTest(TestCase):
    def setUp(self):
        self.nodes = {"eye": 0, "sign": 1}
        shot = CameraBox("eye", .5, 300, 1, (0, 1), (0, 0, 1, 1))
        self.verse = Trigger("EVENTS", "[verse]", (Change(camera=shot),))
        self.key = Trigger("TRIGGERS", 48, (
            Change(lights=((1, 0, 0, 1),) * 8, fade=4800, visibility=(("sign", 0),)),
            Change(visibility=(("sign", -1),))))
        self.scenes = [SimpleNamespace(triggers=(t,)) for t in (self.key, self.verse)]
        self.ids = cue_ids(self.scenes)

    def test_chart_order(self):
        src = compile_chart(midi())
        data = index_chart(src, self.ids)
        self.assertEqual(self.ids, cue_ids(reversed(self.scenes)))
        self.assertEqual(data[:4], b"GXC2")
        self.assertEqual(unpack_from("<I", data, 20), (3,))
        # Equal-tick events stay ordered, velocity zero is a release, and
        # the second beat runs at twice the tempo of the first.
        self.assertEqual(unpack_from("<6I", data, 24), (24000, 0, 24000, 1, 36000, 1))
        self.assertEqual(data[48:], src[24:])
        self.assertEqual(index_chart(src, {})[4:], src[4:])

    def test_venue_steps(self):
        raw = bytearray(bank((self.key,), self.nodes, self.ids))
        tag, size, crc, groups, steps, overrides = unpack_from("<4s5I", raw)
        self.assertEqual((tag, size, groups, steps, overrides), (b"GXQ1", len(raw), 2, 2, 2))
        raw[8:12] = bytes(4)
        self.assertEqual(crc32(raw), crc)
        self.assertEqual(unpack_from("<6I", raw, 24), (0, 0, 0, 0, 2, 0))
        self.assertEqual(unpack_from("<4I", raw, 48), (2, 4800, 0, 1))
        self.assertEqual(unpack_from("<IiIi", raw, 48 + 2 * 184), (1, 0, 1, -1))
        camera = bank((self.verse,), self.nodes, self.ids)
        self.assertEqual(unpack_from("<5I", camera, 48), (1, 0, 0, 0, 0))

    def test_bad_assignment(self):
        with self.assertRaisesRegex(ValueError, "duplicate"):
            bank((self.key, self.key), self.nodes, self.ids)
        with self.assertRaisesRegex(ValueError, "visibility"):
            bank((self.key,), {"eye": 0}, self.ids)
        with self.assertRaisesRegex(ValueError, "duration"):
            bank((Trigger("TRIGGERS", 48, (Change(fade=5, visibility=(("sign", 0),)),)),),
                 self.nodes, self.ids)


if __name__ == "__main__":
    main()
