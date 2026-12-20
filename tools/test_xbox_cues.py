"""Synthetic MIDI and venue assignments, all in memory."""

from struct import pack, unpack_from
from types import SimpleNamespace
from unittest import TestCase, main
from zlib import crc32

from xbox_charts import EVENT, HEADER, compile_chart
from xbox_cues import (Change, Switch, Trigger, animation_switches, bank, combine_triggers,
                       cue_ids, index_chart, venue_triggers)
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
        self.assertEqual(data[:4], b"GXC3")
        self.assertEqual(unpack_from("<I", data, 20), (3,))
        # Equal-tick events stay ordered, velocity zero is a release, and
        # the second beat runs at twice the tempo of the first.
        timeline = unpack_from("<6I", data, 24)
        indices = timeline[::2]
        self.assertEqual(indices, tuple(sorted(set(indices))))
        self.assertEqual(timeline[1::2], (0, 1, 1))
        self.assertEqual([EVENT.unpack_from(data, 48 + i * EVENT.size)[0] for i in indices],
                         [24000, 24000, 36000])
        self.assertEqual(data[48:], src[24:])
        self.assertEqual(index_chart(src, {})[4:], src[4:])

    def test_delayed_commands_across_tempo(self):
        # Begin at tick zero. The tempo doubles after the first 480 GH1 frames.
        chart = compile_chart(midi().replace(b"\x60\xff\x01", b"\0\xff\x01"))
        move = (0x11, [(5, "animate_to"), (5, "arena"), (5, "m"), (0, 10), (0, 60)])
        show = (0x11, [(5, "sign"), (5, "set_showing"), (0, 1)])
        nested = (0x11, [(5, "arena"), (5, "delay_task"), (1, 119.5), show])
        delayed = (0x11, [(5, "arena"), (5, "delay_task"), (2, "wait"), move, nested])
        script = [(0x11, [(5, "func"), (5, "later"), (0x10, [(2, "wait")]), delayed]),
                  (0x11, [(5, "arena"), (5, "add_handlers"), (0x10, [(5, "verse"), show,
                           (0x11, [(5, "later"), (1, 600.5)])])])]
        triggers = venue_triggers(script, None, {b"m": (b"m",)}, nodes={b"sign": 0})
        self.assertEqual([t.delay for t in triggers], [0, 600.5, 720])
        ids = cue_ids([SimpleNamespace(triggers=triggers + (self.key,))])
        indexed = index_chart(chart, ids)
        _, _, _, _, count, size, cues = HEADER.unpack_from(indexed)
        self.assertEqual((count, size, cues), (HEADER.unpack_from(chart)[4] + 2,
                                               HEADER.unpack_from(chart)[5] + 16, 5))
        start = HEADER.size + cues*8
        pool = start + count*EVENT.size
        records = list(EVENT.iter_unpack(indexed[start:pool]))
        events = [records[unpack_from("<I", indexed, HEADER.size + i*8)[0]] for i in range(cues)]
        self.assertEqual([e[:2] for e in events],
                         [(0, 0), (24000, 96), (27013, 120), (30000, 144), (36000, 192)])
        for e, frame in zip(events[2:4], (600.5, 720)):
            self.assertEqual(e[2:5], (0, 255, 127))
            self.assertEqual(unpack_from("<If", indexed, pool + e[5]), (4, frame))
        self.assertEqual(b"".join(EVENT.pack(*e) for e in records if e[4] != 127)
                         + indexed[pool:pool+size-16], chart[HEADER.size:])
        delayed[1][2] = (0, -1)
        with self.assertRaisesRegex(ValueError, "delay_task"):
            venue_triggers(script, None, {b"m": (b"m",)}, nodes={b"sign": 0})

    def test_delayed_cycle_and_ties(self):
        show = (0x11, [(5, "sign"), (5, "set_showing"), (0, 1)])
        script = [(0x11, [(5, "func"), (5, "later"),
                          (0x11, [(5, "arena"), (5, "delay_task"), (0, 480), show])]),
                  (0x11, [(5, "func"), (5, "now"), show])]
        triggers = venue_triggers(script, {("TRIGGERS", 48): ("later", "now")}, {},
                                  nodes={b"sign": 0})
        ids = cue_ids([SimpleNamespace(triggers=triggers + (self.key,))])
        indexed = index_chart(compile_chart(midi()), ids)
        self.assertEqual(HEADER.unpack_from(indexed)[6], 4)
        entries = unpack_from("<8I", indexed, HEADER.size)
        self.assertEqual(entries[1::2], tuple(ids[t.key()] for t in
                         (self.key, triggers[0], self.key, triggers[1])))
        self.assertEqual([EVENT.unpack_from(indexed, 56 + i*EVENT.size)[0]
                          for i in entries[::2]], [24000, 36000, 36000, 36000])
        self.assertEqual(index_chart(compile_chart(midi()), ids, extra_bytes=80), indexed)
        with self.assertRaisesRegex(ValueError, "gameplay arena"):
            index_chart(compile_chart(midi()), ids, extra_bytes=79)

    def test_automatic_gh1_cues(self):
        def track(name, events=b""):
            data = b"\0\xff\x03" + bytes([len(name)]) + name + events + b"\0\xff\x2f\0"
            return pack(">4sI", b"MTrk", len(data)) + data

        data = (pack(">4sIHHH", b"MThd", 6, 1, 4, 100)
                + track(b"TEMPO") + track(b"T1 GEMS")
                + track(b"EVENTS", b"\x64\xff\x01\x07drum_on\0\xff\x01\x05verse")
                + track(b"TRIGGERS", b"\x64\x90\x3c\x64\0\x3d\x64\0\x3c\0\0\x3d\0"))
        names = ["upcoming_drum_on", "kick_drum", "bass_hit", "verse", "music_start"]
        handlers = [(0x10, [(5, name), (0x11, [(5, "arena"), (5, "switch_anim"), (5, "m"),
                                              (0x10, [(5, "range"), (0, i), (0, i)])])])
                    for i, name in enumerate(names)]
        script = [(0x11, [(5, "arena"), (5, "add_handlers"), *handlers])]
        triggers = venue_triggers(script, None, {b"m": (b"m",)})
        merged = combine_triggers((self.verse,), triggers)
        ids = cue_ids([SimpleNamespace(triggers=merged)])
        self.assertEqual(len(ids), 5)
        self.assertEqual(merged[0].steps[0].camera, self.verse.steps[0].camera)
        indexed = index_chart(compile_chart(data, "gh1"), ids)
        self.assertEqual(unpack_from("<I", indexed, 20), (5,))
        steps = {ids[t.key()]: (t.parallel or t.steps)[0].animations[0].start for t in merged}
        hits = []
        for i in range(5):
            event, group = unpack_from("<II", indexed, 24 + i*8)
            sample, tick = EVENT.unpack_from(indexed, 64 + event*EVENT.size)[:2]
            hits.append((sample, tick, steps[group]))
        self.assertEqual(hits, [(0, 0, 0), (19680, 82, 1), (21600, 90, 2),
                                (24000, 100, 3), (192000, 800, 4)])

    def test_other_campaign_drums_in_gh1_venues(self):
        def track(name, events):
            data = b"\0\xff\x03" + bytes([len(name)]) + name + events + b"\0\xff\x2f\0"
            return pack(">4sI", b"MTrk", len(data)) + data

        def song(extra=()):
            tracks = [track(b"TEMPO", b"\x60\xff\x51\x03\x03\xd0\x90"),
                      track(b"BAND DRUMS", b"\x30\xff\x01\x07[play] "
                            b"\x60\xff\x01\x06[idle]\0\xff\x01\x09[allbeat]"),
                      track(b"BAND BASS", b"\x60\xff\x01\x06[play]"), *extra]
            return pack(">4sIHHH", b"MThd", 6, 1, len(tracks), 96) + b"".join(tracks)

        ids = {(b"GH1 UPCOMING", 1, bytes([pitch])): pitch-60 for pitch in (60, 61)}
        for game in ("gh2", "gh80s", "gh2x", None):
            with self.subTest(game=game):
                chart = index_chart(compile_chart(song(), game), ids)
                self.assertEqual(HEADER.unpack_from(chart)[2], 4)
                self.assertEqual(HEADER.unpack_from(chart)[6], 2)
                first, on, second, off = unpack_from("<4I", chart, 24)
                self.assertEqual((on, off), (0, 1))
                # The source idle event at tick 144 follows the tempo change.
                # Its lead at tick 48 must use the earlier tempo.
                for i, sample, tick, pitch in ((first, 0, 0, 60), (second, 12000, 48, 61)):
                    self.assertEqual(EVENT.unpack_from(chart, 40+i*16),
                                     (sample, tick, 3, 144, 0, 25600 + pitch))
                    self.assertEqual(EVENT.unpack_from(chart, 40+(i+1)*16),
                                     (sample, tick, 3, 128, 0, pitch))
        authored = track(b"GH1 UPCOMING", b"\x60\x90\x3d\x64\0\x80\x3d\0")
        data = index_chart(compile_chart(song([authored]), "gh2"), ids)
        self.assertEqual(HEADER.unpack_from(data)[6], 1)
        index, group = unpack_from("<II", data, 24)
        self.assertEqual((group, EVENT.unpack_from(data, 32 + index*16)[0]), (1, 24000))

    def test_live_hit_routes(self):
        play = (0x11, [(5, "arena"), (5, "anim_task"), (5, "lamp"),
                       (0, 100), (0, 0), (2, "slot")])
        show = (0x11, [(5, "sign"), (5, "set_showing"), (0, 1)])
        branch = (0x11, [(5, "switch"), (2, "slot"), (0x10, [(0, 3), show])])
        script = [(0x11, [(5, "arena"), (5, "add_handlers"),
                          (0x10, [(5, "hit_gem"), play, branch])])]
        targets = {b"lamp": (b"lamp",)}
        nodes = {b"sign": 0}
        triggers = venue_triggers(script, None, targets, players=2, nodes=nodes)
        self.assertEqual([t.key() for t in triggers], [(None, i) for i in range(5)])
        self.assertEqual([t.steps[0].animations[0].end for t in triggers], list(range(5)))
        self.assertEqual([t.event for t in triggers if t.steps[0].visibility], [3])
        both = triggers + (self.verse,)
        ids = cue_ids([SimpleNamespace(triggers=both)])
        self.assertEqual(ids, {self.verse.key(): 0})
        raw = bank(both, {b"sign": 0, "eye": 1}, ids, {b"lamp": (0, 1)}, 1)
        self.assertEqual(raw[:4], b"GXQ5")
        self.assertEqual(unpack_from("<5I", raw, 12), (1, 6, 1, 5, 1))
        self.assertEqual(unpack_from("<3I", raw, 32), (5, 1, 0))
        for i in range(5):
            self.assertEqual(unpack_from("<3I", raw, 32 + 24*(1+i)), (i, 1, 0))
        self.assertEqual(raw[32+6*24:32+11*24], bytes(5*24))
        other, = venue_triggers(script, {(None, 9): "hit_gem"}, targets, players=2, nodes=nodes)
        self.assertEqual(other.steps, triggers[4].steps)
        with self.assertRaisesRegex(ValueError, "live hit binding"):
            venue_triggers(script, {(None, 9): "hit_gem"}, targets, players=1)

    def test_hit_function_and_delayed_hit(self):
        show = (0x11, [(5, "sign"), (5, "set_showing"), (0, 1)])
        branch = (0x11, [(5, "if"), (0x11, [(5, "=="), (2, "n"), (0, 2)]), show])
        script = [(0x11, [(5, "func"), (5, "hit_gem"), (0x10, [(2, "n")]), branch])]
        trigger, = venue_triggers(script, None, {}, nodes={b"sign": 0})
        self.assertEqual(trigger.key(), (None, 2))
        script[0][1][-1] = (0x11, [(5, "arena"), (5, "delay_task"), (0, 10), show])
        delayed = venue_triggers(script, None, {}, nodes={b"sign": 0})
        self.assertEqual([t.key() for t in delayed], [(None, i, 10, 1, 0) for i in range(5)])
        self.assertEqual(cue_ids([SimpleNamespace(triggers=delayed)]), {})
        with self.assertRaisesRegex(ValueError, "queue capacity"):
            bank(delayed, {b"sign": 0}, {})
        raw = bank(delayed, {b"sign": 0}, {}, hit_capacity=100)
        self.assertEqual(raw[:4], b"GXQ6")
        self.assertEqual(unpack_from("<II", raw, 32), (5, 100))
        for i in range(5):
            self.assertEqual(unpack_from("<IfII", raw, 40 + 16*i), (i, 10, 1, 0))
            self.assertEqual(unpack_from("<III", raw, 120 + 24*(10+i)), (i, 1, 0))

    def test_live_schedule_phase_and_route_order(self):
        show = (0x11, [(5, "sign"), (5, "set_showing"), (0, 1)])
        later = (0x11, [(5, "arena"), (5, "delay_task"), (1, 120.5), show])
        soon = (0x11, [(5, "arena"), (5, "delay_task"), (0, 20), show])
        script = [(0x11, [(5, "func"), (5, "a"), later, soon]),
                  (0x11, [(5, "func"), (5, "b"), show])]
        routes = venue_triggers(script, {(None, 6): ("a", "b")}, {}, players=2, nodes={b"sign": 0})
        raw = bank(routes, {b"sign": 0}, {}, hit_capacity=4)
        self.assertEqual([unpack_from("<IfII", raw, 40 + 16*i) for i in range(3)],
                         [(6, 0, 2, 1), (6, 20, 2, 0), (6, 120.5, 2, 0)])
        self.assertEqual([unpack_from("<I", raw, 88 + 24*(10+i))[0] for i in range(3)],
                         [2, 1, 0])

    def test_crowd_lighting(self):
        show = (0x11, [(5, "sign"), (5, "set_showing"), (0, 1)])
        delay = (0x11, [(5, "arena"), (5, "delay_task"), (0, 1920), show])
        names = ["set_lights_bad", "set_lights_okay_verse", "set_lights_okay_solo",
                 "set_lights_great_chorus"]
        script = [(0x11, [(5, "func"), (5, name), show]) for name in names]
        script[-1][1].append(delay)
        triggers = venue_triggers(script, None, {}, players=2, nodes={b"sign": 0})
        self.assertEqual([t.event for t in triggers], [10, 11, 13, 15, 15])
        ids = cue_ids([SimpleNamespace(triggers=triggers)])
        self.assertEqual(len(ids), 4)
        chart = index_chart(compile_chart(midi()), ids)
        self.assertEqual(HEADER.unpack_from(chart)[6], 1)
        self.assertEqual(unpack_from("<I", chart, 28)[0], ids[self.verse.key()])
        for bad in (None, (1, 1), (2, 1), (0, float("inf")), (1, 1 + 1e-10)):
            with self.assertRaisesRegex(ValueError, "thresholds"):
                bank(triggers, {b"sign": 0}, ids, excitement=bad)
        raw = bank(triggers, {b"sign": 0}, ids, excitement=(15, 70), players=2)
        self.assertEqual(raw[:4], b"GXQ7")
        self.assertEqual(unpack_from("<II", raw, 32), (1, 5))
        controls = [ids[b"EVENTS", 0, name] for name in
                    (b"[music_start]", b"[verse]", b"[chorus]", b"[solo]")]
        self.assertEqual(unpack_from("<4I2fI", raw, 40), (*controls, 15, 70, 2))
        self.assertEqual(unpack_from("<IfII", raw, 68), (15, 1920, 1, 0))
        for step, channel in enumerate((10, 11, 13, 15, 17)):
            self.assertEqual(unpack_from("<III", raw, 84 + (4+channel)*24), (step, 1, 0))
        simple = bank(triggers[:-1], {b"sign": 0}, ids, excitement=(15, 70))
        self.assertEqual(unpack_from("<II", simple, 32), (0, 0))

    def test_multiplayer_visibility(self):
        multiplayer = (0x11, [(5, "game"), (5, "multiplayer")])
        show = (0x11, [(5, "arena::sign"), (5, "set_showing"), (0, 1)])
        hide = (0x11, [(5, "sign"), (5, "set_showing"), (0, 0)])
        branch = (0x11, [(5, "if_else"), multiplayer, (0x11, [(5, "do"), show]), hide])
        script = [(0x11, [(5, "arena"), (5, "add_handlers"), (0x10, [(5, "verse"), branch])])]
        for players in (1, 2):
            trigger, = venue_triggers(script, None, {}, players=players, nodes={b"sign": 0})
            self.assertEqual(trigger.steps[0].visibility, ((b"sign", players - 1),))
        with self.assertRaisesRegex(ValueError, "dynamic venue condition"):
            venue_triggers(script, None, {})
        self.assertEqual(venue_triggers(script, {}, {}), ())

    def test_venue_steps(self):
        raw = bytearray(bank((self.key,), self.nodes, self.ids))
        tag, size, crc, groups, steps, overrides, actions, slots = unpack_from("<4s7I", raw)
        self.assertEqual((tag, size, groups, steps, overrides, actions, slots),
                         (b"GXQ4", len(raw), 2, 2, 2, 0, 0))
        raw[8:12] = bytes(4)
        self.assertEqual(crc32(raw), crc)
        self.assertEqual(unpack_from("<12I", raw, 32), (0,)*6 + (0, 2, 0, 0, 0, 0))
        self.assertEqual(unpack_from("<4I", raw, 80), (2, 4800, 0, 1))
        self.assertEqual(unpack_from("<IiIi", raw, 80 + 2 * 192), (1, 0, 1, -1))
        camera = bank((self.verse,), self.nodes, self.ids)
        self.assertEqual(unpack_from("<5I", camera, 80), (1, 0, 0, 0, 0))

    def test_independent_cycles(self):
        script = Trigger("TRIGGERS", 48, tuple(Change(animations=(Switch(b"m", i, i),))
                                              for i in range(17)))
        authored = Trigger("TRIGGERS", 48, self.key.steps * 5 + self.key.steps[:1])
        triggers = combine_triggers((authored,), (script,))
        raw = bank(triggers, self.nodes, self.ids, {b"m": (0, 1)}, 1)
        self.assertEqual(unpack_from("<6I", raw, 56), (0, 11, 0, 11, 17, 0))
        self.assertEqual(len(raw), 80 + (11 + 17)*192 + 11*8 + 17*24 + 84)

    def test_literal_switch(self):
        targets = {b"pair": (b"left", b"right")}
        args = [(5, "arena"), (5, "switch_anim_rt"), (5, "pair"),
                (0x10, [(5, "loop"), (0, 20), (0, 0)]),
                (0x10, [(5, "scale"), (1, .5)]), (0x10, [(5, "blend"), (0, 4)])]
        self.assertEqual(animation_switches((0x11, args), targets),
                         tuple(Switch(name, 20, 0, True, True, .5, 4) for name in targets[b"pair"]))
        args[1] = (5, "switch_anim")
        self.assertEqual(animation_switches((0x11, args), targets, hold=True)[0],
                         Switch(b"left", 20, 20, True, False, .5, 4))
        args[3] = (0x10, [(5, "range"), (2, "variable"), (0, 10)])
        with self.assertRaisesRegex(ValueError, "unsupported"):
            animation_switches((0x11, args), targets)

    def test_handler_expansion(self):
        script = [
            (0x11, [(5, "arena"), (5, "add_handlers"),
                    (0x10, [(5, "kick"), (0x11, [(5, "flash"), (5, "bulb"), (0, 12)]),
                            (0x11, [(5, "arena"), (5, "dim")])])]),
            (0x11, [(5, "func"), (5, "dim"), (0x11, [(5, "flash"), (5, "bulb"), (0, 0)])]),
            (0x11, [(5, "func"), (5, "flash"), (0x10, [(2, "object"), (2, "end")]),
                    (0x11, [(5, "game"), (5, "switch_anim"), (2, "object"),
                            (0x10, [(5, "range"), (0, 1), (2, "end")])])])]
        targets = {b"bulb": (b"lamp",)}
        bindings = {("TRIGGERS", 48): ("kick", "dim")}
        trigger, = venue_triggers(script, bindings, targets)
        bright, dim = Switch(b"lamp", 1, 12), Switch(b"lamp", 1, 0)
        self.assertEqual(trigger.steps, (Change(animations=(bright, dim)), Change(animations=(dim,))))
        with self.assertRaisesRegex(ValueError, "arguments"):
            venue_triggers(script, {("TRIGGERS", 48): "flash"}, targets)
        script[1][1][2] = (0x11, [(5, "kick")])
        with self.assertRaisesRegex(ValueError, "recursive"):
            venue_triggers(script, bindings, targets)

    def test_timed_tasks(self):
        beat = (0x11, [(5, "arena"), (5, "anim_task"), (5, "pair"),
                       (0, 480), (1, 32.), (0, 8)])
        panel = (0x11, [(5, "game"), (5, "anim_task"), (5, "lamp"),
                        (0, 200), (0, 8), (0, 32)])
        resume = (0x11, [(5, "animate_to"), (5, "arena"), (5, "lamp"), (0, 12), (0, 96)])
        script = [(0x11, [(5, "arena"), (5, "add_handlers"),
                          (0x10, [(5, "verse"), beat, panel]),
                          (0x10, [(5, "chorus"), resume])])]
        targets = {b"pair": (b"left", b"right"), b"lamp": (b"left",)}
        triggers = venue_triggers(script, None, targets)
        ids = cue_ids([SimpleNamespace(triggers=triggers)])
        raw = bank(triggers, {}, ids, {b"left": (0, 1), b"right": (1, 1)}, 2)
        at = 32 + len(ids)*24 + 2*192
        self.assertEqual([unpack_from("<I4fI", raw, at + i*24) for i in range(4)], [
            (0, 32, 8, 480, 0, 4), (1, 32, 8, 480, 0, 4),
            (0, 8, 32, 200, 0, 6), (0, 0, 12, 96, 0, 12)])
        self.assertEqual(Switch(b"left", 0, 12, duration=0, from_current=True).encode({b"left": 0}),
                         Switch(b"left", 12, 12).encode({b"left": 0}))
        resume[1][-1] = (0, -1)
        with self.assertRaisesRegex(ValueError, "negative animation duration"):
            venue_triggers(script, None, targets)
        resume[1][-1] = (0x11, [(5, "random_int"), (0, 1), (0, 100)])
        with self.assertRaisesRegex(ValueError, "task arguments"):
            venue_triggers(script, None, targets)

    def test_animation_only(self):
        change = Change(animations=(Switch(b"move", 480, 0, True, True, -2, .5),
                                    Switch(b"sign", 3, 3, True, scale=0)))
        triggers = (Trigger("TRIGGERS", 48, (change,)),)
        drivers = {b"sign": (1, 2), b"move": (3, 1)}
        raw = bank(triggers, self.nodes, self.ids, drivers, 4)
        self.assertEqual(unpack_from("<2I", raw, 24), (2, 2))
        at = 80 + 192
        self.assertEqual(unpack_from("<2I", raw, at - 8), (0, 2))
        self.assertEqual(unpack_from("<I4fI", raw, at), (1, 480, 0, 2, .5, 3))
        self.assertEqual(unpack_from("<I4fI", raw, at + 24), (0, 3, 3, 1, 0, 0))
        self.assertEqual(raw[at + 48:], pack("<II56xf16xII56xf16x", 1, 2, 1., 3, 1, 1.))
        with self.assertRaisesRegex(ValueError, "track span"):
            bank(triggers, self.nodes, self.ids, drivers, 3)
        with self.assertRaisesRegex(ValueError, "animation switch"):
            bank(triggers, self.nodes, self.ids)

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
