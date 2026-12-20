"""Synthetic directory, object linking and native bank checks."""

from math import tau
from struct import pack, unpack_from
import unittest
import zlib

from xbox_milo import MARK, STORED, DEFLATED, SIZED, Rig, directory, light_node, animated_uv
from xbox_geometry import DRAW, HEADER as GEOMETRY_HEADER, RANGE, SPAN, ENVIRONMENT, Light, Lighting
from xbox_textures import INTENSIFY, PASS, Material, ENVIRON, PROJECTED, REFLECTED
from xbox_motion import (character, MaterialKeys, Play, TEXTURE, TINT, UV_KEYS, TRACK, PLAY, NONE,
                         UV_CENTER, UV_ROTATE_CENTER, UV_ROTATE_ORIGIN,
                         FILTER, CLOCK, FrameFilter, BeatClock, PATH, HEADER as MOTION_HEADER)
from xbox_charts import HEADER as CHART, EVENT, RATE
from xbox_highway import CameraBox, TrackLayout, roles
from xbox_scenes import Cast, Scene, Scenes


def word(n):
    return pack("<I", n)


def string(s):
    return word(len(s)) + s


IDENTITY = pack("<12f", 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0)
HEADER = word(1) + string(b"") + bytes(1) + string(b"note")
ROOT = word(17) + MARK + word(255)


def raw(version, objects):
    header = word(version)
    if version != 10:
        header += string(b"ObjectDir") + string(b"root") + bytes(8)
    header += word(len(objects)) + b"".join(string(k) + string(n) for k, n, _ in objects)
    header += word(1) + string(b"outside") if version == 10 else ROOT + MARK
    return header + b"".join(body + MARK for _, _, body in objects)


def wrapped(data, magic):
    chunks = [data[:23], data[23:]]
    blocks = []
    for chunk in chunks:
        block = chunk if magic == STORED else zlib.compress(chunk)[2:-4]
        blocks.append((word(len(chunk)) if magic == SIZED else b"") + block)
    return (pack("<4I", magic, 24, 2, max(map(len, chunks))) +
            b"".join(word(len(b)) for b in blocks) + b"".join(blocks))


def mesh(owner=b"", legacy=False, children=()):
    body = word(25) + word(8) if legacy else word(28) + HEADER + word(9)
    body += IDENTITY * 2
    if legacy:
        body += word(len(children)) + b"".join(map(string, children))
    body += bytes(9) + string(b"stale" if legacy else b"bone")
    body += word(3) + b"\1" + bytes(20) + string(b"base") + string(owner) + bytes(9)
    body += bytes(8) if owner else word(3) + IDENTITY * 3 + pack("<I3H", 1, 0, 1, 2)
    body += word(1) + b"\1"
    return body + (string(b"bone") + bytes(12) + IDENTITY * 4 if owner else bytes(4))


def material(following, mode=0, matrix=IDENTITY):
    return (word(28) + HEADER + word(1) + pack("<4f", 1, 1, 1, 1) + bytes(8) +
            word(mode) + word(0) + matrix + string(b"diffuse") + string(following) + b"\1" + bytes(47))


def names(items):
    return word(len(items)) + b"".join(map(string, items))


def group(members, showing=True, order=0.):
    return (word(12) + HEADER + word(4) + bytes(8) + word(9) + IDENTITY * 2 + bytes(13) +
            word(3) + pack("<B16xf", showing, order) + names(members) + bytes(12))


def view(children, draws, owner=b"", drivers=(), filters=()):
    anim = word(0) + word(len(filters)) + b"".join(filters) + names(drivers)
    return (word(7) + anim + word(8) + IDENTITY * 2 + names(children) + bytes(13) +
            word(1) + b"\1" + names(draws) + bytes(16) + string(owner))


def scene(following=b"", groups=()):
    # BC1 endpoint 0 > endpoint 1 keeps the block in four-color mode.
    bitmap = pack("<BBIBHHH19x", 1, 4, 8, 0, 4, 4, 2) + bytes([2, 3, 0, 1, 4, 5, 6, 7])
    tex = word(10) + HEADER + pack("<III", 4, 4, 4) + bytes(13) + bitmap
    return Rig(directory(wrapped(raw(25, [
        (b"Mesh", b"copy", mesh(b"source")),
        (b"Mesh", b"source", mesh()),
        (b"Trans", b"bone", word(9) + HEADER + IDENTITY * 2 + bytes(13)),
        (b"Mat", b"base", material(b"overlay")),
        (b"Mat", b"overlay", material(following)),
        (b"Tex", b"diffuse", tex),
        *((b"Group", name, body) for name, body in groups),
    ]), SIZED)))


class SceneTests(unittest.TestCase):
    def test_wrappers_and_false_marker(self):
        data = raw(24, [(b"Mesh", b"\xff", word(25))])
        for magic in (STORED, DEFLATED, SIZED):
            source = directory(wrapped(data, magic))
            self.assertEqual(source.root, (b"ObjectDir", b"root", ROOT))
            self.assertEqual(source.objects[b"Mesh", b"\xff"], word(25))

    def test_invalid_boundaries(self):
        data = raw(24, [(b"Mesh", b"x", word(25))])
        blob = wrapped(data, SIZED)
        for broken in (data[:-1], blob[:-1], blob[:12] + word(1) + blob[16:],
                       blob[:4] + word(20) + blob[8:], blob[:24] + word(22) + blob[28:]):
            with self.assertRaises(ValueError):
                directory(broken)

    def test_legacy_children(self):
        source = directory(raw(10, [(b"Mesh", b"child", mesh(legacy=True)),
                                    (b"Mesh", b"parent", mesh(legacy=True, children=(b"child",)))]))
        self.assertEqual(source.externals, (b"outside",))
        rig = Rig(source)
        self.assertEqual(rig.nodes, {b"parent": 0, b"child": 1})
        self.assertEqual(rig.parents[1], 0)

    def test_shared_geometry_and_passes(self):
        rig = scene()
        banks = rig.banks([b"copy", b"source"])
        tag, _, ranges, count, offset = unpack_from("<4s4I", banks.geometry)
        self.assertEqual((tag, ranges, count), (b"GXG3", 1, 4))
        draws = [DRAW.unpack_from(banks.geometry, offset + i * DRAW.size) for i in range(count)]
        self.assertEqual(draws, [(0, rig.nodes[name], mid, skin, 1)
                                 for name, skin in ((b"copy", 1), (b"source", 0))
                                 for mid in (0, 1)])
        self.assertEqual(unpack_from("<4s4xII", banks.motion), (b"GXM3", 3, 1))
        tag, _, images, passes, offset = unpack_from("<4s4I", banks.textures)
        self.assertEqual((tag, images, passes), (b"GXT2", 1, 2))
        self.assertEqual(PASS.unpack_from(banks.textures, offset)[3], INTENSIFY)
        self.assertEqual(next(iter(banks.images)).data, bytes([3, 2, 1, 0, 5, 4, 7, 6]))

    def test_actor_skin_and_prop_attachment(self):
        stage = scene()
        actor = scene(groups=((b"outfit", group((b"copy",), False)),))
        original = stage.nodes.copy()
        cast = Cast("coat", "axe")
        models = {("outfit", "coat"): (actor, (b"outfit",), 0.),
                  ("guitar", "axe"): (actor, (b"source",), 1.)}
        with self.assertRaisesRegex(ValueError, "socket"):
            cast.mount(stage, models, {b"lead": b"bone"}, hand=b"unknown")
        self.assertEqual(stage.nodes, original)
        mounted = cast.mount(stage, models, {b"lead": b"bone"}, hand=b"bone")
        lead, guitar = mounted[b"lead"], mounted[b"guitar"]
        self.assertTrue(original.items() <= stage.nodes.items())
        self.assertEqual(stage.parents[stage.nodes[b"lead"]], original[b"bone"])
        self.assertEqual(stage.parents[lead[b"bone"]], stage.nodes[b"lead"])
        self.assertEqual(stage.parents[stage.nodes[b"guitar"]], lead[b"bone"])
        self.assertEqual(stage.parents[guitar[b"source"]], guitar[b"bone"])
        self.assertEqual(actor.nodes.keys(), lead.keys())
        clip = (word(7) + word(5) + bytes(9) + pack("<3f", 0, 1, 30) + bytes(33)
                + names((b"bone.pos",)) + word(2) + bytes(16) + pack("<6f", 0, 0, 0, 1, 2, 3))
        channels = character(clip, lead).channels
        banks = stage.banks([b"lead", b"guitar"], clips=[channels],
                            plays=[Play(0, ((0, 0.), (1600, 1.)))])
        header = MOTION_HEADER.unpack_from(banks.motion)
        self.assertEqual(header[2:6], (len(stage.nodes), 3, 1, 1))
        start = MOTION_HEADER.size + 52 * len(stage.nodes)
        self.assertEqual(unpack_from("<I", banks.motion, start + 208)[0], lead[b"bone"])
        self.assertEqual(TRACK.unpack_from(banks.motion, start + 3*208)[0], lead[b"bone"])
        _, _, ranges, count, offset = unpack_from("<4s4I", banks.geometry)
        self.assertEqual((ranges, count), (1, 4))
        draws = [DRAW.unpack_from(banks.geometry, offset + i*DRAW.size) for i in range(count)]
        self.assertEqual(draws, [(0, lead[b"copy"], i, 2, 1) for i in (0, 1)] +
                         [(0, guitar[b"source"], i, 0, 1) for i in (2, 3)])
        self.assertEqual(unpack_from("<II", banks.textures, 8), (1, 4))
        self.assertEqual(SPAN.unpack_from(banks.geometry, offset - 3*SPAN.size),
                         (0, 2, lead[b"outfit"], 0))
        self.assertEqual(SPAN.unpack_from(banks.geometry, offset - 2*SPAN.size),
                         (2, 4, stage.nodes[b"lead"], 1))
        self.assertEqual(SPAN.unpack_from(banks.geometry, offset - SPAN.size),
                         (2, 4, stage.nodes[b"guitar"], 1))
        self.assertEqual(stage.draw_list()[0][-2:], (b"lead/copy", b"guitar/source"))
        keys = MaterialKeys((b"guitar", b"base"), 0, TEXTURE, ((b"diffuse", 0.),))
        animated = stage.banks([b"lead", b"guitar"], clips=[(keys,)], plays=[Play(0, None)])
        self.assertEqual(unpack_from("<I", animated.motion, start + 3*208)[0], 2)
        with self.assertRaisesRegex(ValueError, "attachment"):
            stage.attach(b"lead", actor, b"bone")
        with self.assertRaisesRegex(ValueError, "attachment"):
            stage.attach(b"bass", actor, b"missing")

    def test_pass_cycle(self):
        with self.assertRaisesRegex(ValueError, "cyclic material"):
            scene(b"base").banks([b"source"])

    def test_projected_and_reflected_multipass(self):
        rig = scene()
        matrix = pack("<12f", 0, 2, 0, -4, 0, 0, 0, 0, 8, 12, 4, -8)
        rig.source.objects[b"Mat", b"base"] = material(b"overlay", 3, matrix)
        rig.source.objects[b"Mat", b"overlay"] = material(b"", 5, matrix)
        data = rig.banks([b"source"]).textures
        offset, _, stride = unpack_from("<3I", data, 16)
        self.assertEqual(stride, 108)
        a, b = (PASS.unpack_from(data, offset + i*stride) for i in range(2))
        self.assertEqual(a[0], b[0])
        self.assertEqual(a[14:], (PROJECTED, 0, .5, 0, -2, 0, 0, -.125, -1, -.25, 0, 0, 3))
        self.assertEqual(b[14:], (REFLECTED, 0, 2, 0, 0, 0, 0, -8, 0, -4, 0, 0, 0))

    def test_invalid_projector(self):
        rig = scene()
        for matrix in (bytes(48), pack("<f", float("nan")) + IDENTITY[4:]):
            rig.source.objects[b"Mat", b"base"] = material(b"", 3, matrix)
            with self.assertRaisesRegex(ValueError, "projector|basis"):
                rig.banks([b"source"])

    def test_legacy_material_animation(self):
        bitmap = pack("<BBIBHHH19x", 1, 4, 8, 0, 4, 4, 2) + bytes(8)
        tex = word(8) + pack("<III", 4, 4, 4) + bytes(13) + bitmap
        # The first stage has no keys. The second has a translation and
        # selects an animated-only texture, then clears it at frame 12.
        body = (word(5) + bytes(12) + string(b"base") + word(2) + bytes(16) +
                word(2) + pack("<8f", 0, 0, 0, 0, .25, .5, 0, 12) + bytes(8) +
                word(2) + string(b"flash") + pack("<f", 0) + string(b"") +
                pack("<f", 12) + bytes(12))
        rig = Rig(directory(raw(10, [
            (b"Mesh", b"model", mesh(legacy=True)),
            (b"Tex", b"flash", tex),
            (b"MatAnim", b"pulse", body),
        ])))
        clip = rig.material_animation(b"pulse", {1: (1, unpack_from("<12f", IDENTITY))})
        tint = MaterialKeys(b"base", 0, TINT, ((1., 0., 0., .5, 0.), (0., 1., 0., 1., 12.)))
        result = rig.banks([b"model"], [clip + (tint,)], [Play(0, ((0, 0.), (48000, 12.)))],
                           overrides={b"base": (Material(), Material())})
        data = result.motion
        self.assertEqual(len(result.images), 1)
        tag, length, nodes, skins, tracks, plays, workspace, checksum, targets = unpack_from("<4s8I", data)
        self.assertEqual((tag, length, nodes, skins, tracks, plays, workspace, targets),
                         (b"GXM3", len(data), 1, 0, 3, 1, 128 + 2*88, 2))
        self.assertEqual(checksum, zlib.crc32(data[:28] + bytes(4) + data[32:]))
        self.assertEqual(unpack_from("<2I", data, 40 + 52), (0, 1))
        uv, image, color = (TRACK.unpack_from(data, 100 + i * TRACK.size) for i in range(3))
        self.assertEqual([(c[0], c[1], c[3]) for c in (uv, image, color)],
                         [(1, UV_KEYS, 2), (1, TEXTURE, 2), (0, TINT, 2)])
        self.assertEqual(unpack_from("<7f", data, uv[2] + 28), (1, 0, 0, 1, -.25, .5, 12))
        self.assertEqual(unpack_from("<IfIf", data, image[2]), (0, 0., NONE, 12.))
        self.assertEqual(unpack_from("<5f", data, color[2]), (1, 0, 0, .5, 0))
        at = 100 + 3*TRACK.size
        self.assertEqual(PLAY.unpack_from(data, at), (0, 48000, 0, 0, 0, 3, 0, len(data), 0))
        self.assertEqual(CLOCK.unpack_from(data, at + PLAY.size), (len(data)-16, 2))

    def test_rotating_stage_clock(self):
        positions = pack("<8f", 0, 0, 0, 0, 1, 2, 0, 20)
        scales = pack("<8f", 1, 2, 1, 5, 3, 4, 1, 15)
        rotations = pack("<12f", 0, 0, 0, 0, 0, 0, tau, 10, 0, 0, 2*tau, 20)
        body = (word(5) + bytes(12) + string(b"base") + word(1) + word(2) + positions +
                word(2) + scales + word(3) + rotations + bytes(16))
        rig = Rig(directory(raw(10, [
            (b"View", b"top", view([b"model"], [b"model"], drivers=[b"spin"])),
            (b"Mesh", b"model", mesh(legacy=True)),
            (b"MatAnim", b"spin", body),
        ])), section=b"top")
        for mode, kind in ((1, UV_ROTATE_CENTER), (4, UV_ROTATE_ORIGIN)):
            data = rig.banks(section_clock=((0, 0), (96000, 20)),
                             overrides={b"base": (Material(),)},
                             bases={b"spin": {0: (mode, unpack_from("<12f", IDENTITY))}}).motion
            node, channel, start, count, _, _ = TRACK.unpack_from(data, MOTION_HEADER.size + 2*52 + 4)
            self.assertEqual((node, channel, count), (0, kind, 5))
            keys = [unpack_from("<8f", data, start + i * 32) for i in range(count)]
            self.assertEqual([k[-1] for k in keys], [0, 5, 10, 15, 20])
            self.assertEqual(keys[0][:4], (0, 0, 1, 2))
            self.assertEqual(keys[2][:4], (.5, 1, 2, 3))
            self.assertEqual(keys[-1][:4], (1, 2, 3, 4))
            for i, k in enumerate(keys):
                self.assertAlmostEqual(k[6], tau * i / 2, places=5)

    def test_scale_preserves_basis_and_step_keys(self):
        matrix = (0, 2, 0, -3, 0, 0, 0, 0, 1, .25, .5, 0)
        positions = pack("<8f", 0, 0, 0, 0, 1, 0, 0, 10)
        scales = pack("<16f", 1, 1, 1, 0, 2, 3, 1, 5, 4, 5, 1, 5, 6, 7, 1, 10)
        kind, keys = animated_uv(1, matrix, positions, scales, b"")
        self.assertEqual(kind, UV_CENTER)
        self.assertEqual(keys[1:3], ((0, -2, 3, 0, .5, 0, 5), (0, -4, 5, 0, .5, 0, 5)))
        kind, keys = animated_uv(4, matrix, b"", scales, b"")
        self.assertEqual(kind, UV_KEYS)
        self.assertEqual(keys[-1], (0, -6, 7, 0, .25, .5, 10))

    def test_invalid_uv_curve(self):
        basis = unpack_from("<12f", IDENTITY)
        for invalid in (pack("<4f", float("nan"), 0, 0, 1),
                        pack("<8f", 1, 2, 3, 4, 0, 0, 0, 1)):
            with self.assertRaisesRegex(ValueError, "vector curve"):
                animated_uv(1, basis, b"", b"", invalid)
        with self.assertRaisesRegex(ValueError, "texture axes"):
            animated_uv(4, (0.,)*12, b"", bytes(16), b"")

    def test_scripted_gameplay_scenes(self):
        trans = (word(4) + word(0) + word(1) + pack("<Iff", 0, .5, 7) + word(0)
                 + word(1) + b"\1" + bytes(20))
        rig = Rig(directory(raw(10, [
            (b"View", b"stage", view([b"model"], [b"model"], drivers=[b"move"])),
            (b"TransAnim", b"move", trans + string(b"model") + word(0) + word(1)
             + pack("<4f", 1, 2, 3, 4) + string(b"move")),
            (b"Mesh", b"model", mesh(legacy=True)),
        ])), section=b"stage")
        script = [(0x11, [(5, "arena"), (5, "add_handlers"),
                          (0x10, [(5, "verse"), (0x11, [(5, "arena"), (5, "switch_anim"),
                                  (5, "move"), (0x10, [(5, "loop"), (0, 0), (0, 480)])])])])]
        camera = CameraBox(b"stage", .5, 300, 1, (0, 1), (0, 0, 1, 1))
        layout = TrackLayout(camera, camera, tuple(range(5)), 4, 1, 1, 48,
                             dict.fromkeys(("score", "streak", "multiplier"), (0, 0, 0, 1)),
                             dict.fromkeys(roles(), "piece"))
        scenes = [Scene.gameplay(n, rig, 0, camera, ((0, 0, 0, 1),)*8, (layout,)*n,
                                 {"piece": [b"model"]}, script=script,
                                 overrides={b"base": (Material(),)})
                  for n in (1, 2)]
        class Packs:
            def add(self, tag, stream):
                data = stream.read()
                payloads.setdefault(tag, []).append(data)
                return 0, 0, len(data), 0

        payloads = {}
        packed = Scenes(Packs(), scenes, set(), 0, 20)
        self.assertEqual(packed.kinds, {1: 1, 2: 2})
        self.assertEqual(payloads[b"GXQ4"][0], payloads[b"GXQ4"][1])
        self.assertEqual(unpack_from("<5I", payloads[b"GXQ4"][0], 12), (1, 1, 0, 1, 1))
        self.assertEqual(payloads[b"GXQ4"][0][-20:], FrameFilter().encode())
        script[0][1][2][1][1] = (0x11, [(5, "arena"), (5, "anim_task"), (5, "move"),
                                        (0, 480), (0, 0), (0, 8)])
        task = Scene.gameplay(1, rig, 0, camera, scenes[0].lights, (layout,),
                              {"piece": [b"model"]}, script=script,
                              overrides={b"base": (Material(),)})
        Scenes(Packs(), [task, scenes[1]], set(), 0, 20)
        self.assertEqual(payloads[b"GXQ4"][2][-20:], FrameFilter(.5, 7).encode())
        self.assertEqual(unpack_from("<2I", payloads[b"GXM3"][0], 16), (1, 0))
        self.assertEqual([len(blob) for blob in payloads[b"GXH1"]], [1124, 2232]*2)
        script[0][1][2][1][0] = (5, "hit_gem")
        live = Scene.gameplay(2, rig, 0, camera, scenes[0].lights, (layout, layout),
                              {"piece": [b"model"]}, script=script,
                              overrides={b"base": (Material(),)})
        mixed = Scenes(Packs(), [scenes[0], live], set(), 0, 20)
        cues, = payloads[b"GXQ5"]
        self.assertEqual(unpack_from("<5I", cues, 12), (1, 5, 0, 5, 1))
        self.assertEqual(cues[32:56], bytes(24))
        self.assertEqual(mixed.peak[3], 20*36 + len(cues) + ((len(rig.nodes)+3) & ~3))
        action = script[0][1][2][1][1]
        script[0][1][2][1][1] = (0x11, [(5, "arena"), (5, "delay_task"), (0, 200), action])
        delayed = Scene.gameplay(2, rig, 0, camera, scenes[0].lights, (layout, layout),
                                 {"piece": [b"model"]}, script=script,
                                 overrides={b"base": (Material(),)})
        queued = Scenes(Packs(), [scenes[0], delayed], set(), 0, 20)
        scheduled, = payloads[b"GXQ6"]
        self.assertEqual(unpack_from("<II", scheduled, 32), (5, 20))
        self.assertEqual(queued.peak[3], 20*(36+16) + ((len(scheduled)+len(rig.nodes)+7) & ~7))
        script[0][1][2][1][0] = (5, "set_lights_great_verse")
        lit = Scene.gameplay(2, rig, 0, camera, scenes[0].lights, (layout, layout),
                             {"piece": [b"model"]}, script=script, excitement=(20, 60),
                             overrides={b"base": (Material(),)})
        venue = Scenes(Packs(), [scenes[0], lit], set(), 0, 20)
        lighting, = payloads[b"GXQ7"]
        self.assertEqual(unpack_from("<5I", lighting, 12), (4, 1, 0, 1, 1))
        self.assertEqual(unpack_from("<2fI", lighting, 56), (20, 60, 2))
        self.assertEqual(unpack_from("<IfII", lighting, 68), (14, 200, 1, 0))
        self.assertEqual(venue.peak[3], 20*36 + 4*16 + ((len(lighting)+len(rig.nodes)+7) & ~7))

    def test_section_clocks_and_shared_keys(self):
        chart = (CHART.pack(b"GXC1", 960, 1, RATE, 1, 7, 0) +
                 EVENT.pack(24000, 960, 0, 255, 81, 0) + word(3) + (250000).to_bytes(3, "big"))
        clock = BeatClock(chart).venue(1920)
        self.assertEqual(clock, ((0, 0.), (24000, 480.), (36000, 960.)))
        outer = pack("<Iff", 0, .5, 7)
        inner = pack("<IffB", 1, 0, 480, 1)
        trans = word(4) + bytes(12) + word(1) + b"\1" + bytes(20)
        source = directory(raw(10, [
            (b"View", b"top", view([b"model"], [b"model"], drivers=[b"sub", b"pulse", b"skip"],
                                   filters=[outer])),
            (b"View", b"sub", view([], [], drivers=[b"move"], filters=[inner])),
            (b"TransAnim", b"move", trans + string(b"model") + bytes(8) + string(b"keys")),
            (b"TransAnim", b"keys", trans + string(b"other") + word(0) + word(1) +
             pack("<4f", 1, 2, 3, 4) + string(b"keys")),
            (b"MatAnim", b"pulse", word(5) + bytes(12) + string(b"base") + word(0) +
             string(b"images") + bytes(8)),
            (b"MatAnim", b"images", word(5) + bytes(12) + string(b"other") + word(1) +
             bytes(12) + word(1) + string(b"") + pack("<f", 2) + bytes(12)),
            (b"Mesh", b"model", mesh(legacy=True)),
        ]))
        rig = Rig(source, section=b"top")
        with self.assertRaisesRegex(ValueError, "unresolved animation"):
            rig.section_tracks(b"top")
        switched = rig.banks(switched=[b"move", b"pulse"], scripted=[b"skip"],
                             overrides={b"base": (Material(),)})
        self.assertEqual(switched.drivers, {b"move": (0, 1), b"pulse": (1, 1)})
        header = MOTION_HEADER.unpack_from(switched.motion)
        self.assertEqual((header[4:6], header[8:]), ((2, 0), (1, 0)))
        data = rig.banks(section_clock=clock, scripted=[b"skip"],
                         overrides={b"base": (Material(),)}).motion
        header = MOTION_HEADER.unpack_from(data)
        self.assertEqual((header[4], header[5], header[8], header[9]), (2, 2, 1, 1))
        at = MOTION_HEADER.size + header[2]*52 + 4
        move = TRACK.unpack_from(data, at)
        self.assertEqual(move[:2], (rig.nodes[b"model"], PATH))
        self.assertEqual(unpack_from("<4f", data, move[2]), (1, 2, 3, 4))
        self.assertEqual(TRACK.unpack_from(data, at + TRACK.size)[:2], (0, TEXTURE))
        at += 2 * TRACK.size
        first, second = PLAY.unpack_from(data, at), PLAY.unpack_from(data, at + PLAY.size)
        self.assertEqual((first[6], second[6], first[8], second[8]), (0, 0, 2, 1))
        self.assertEqual(CLOCK.unpack_from(data, at + 2*PLAY.size), (first[7] - 24, 3))
        self.assertEqual(FILTER.unpack_from(data, first[7]), (.5, 7, 0, 0, 0))
        self.assertEqual(FILTER.unpack_from(data, first[7] + FILTER.size), (1, 0, 0, 480, 1))
        self.assertEqual(FILTER.unpack_from(data, second[7]), (.5, 7, 0, 0, 0))

        # A reusable venue follows the selected arrangement. No tempo table
        # from a particular song should be stored with the stage.
        shared = rig.banks(scripted=[b"skip"], overrides={b"base": (Material(),)}).motion
        self.assertEqual(MOTION_HEADER.unpack_from(shared)[9], 0)
        self.assertEqual(len(data) - len(shared), CLOCK.size + 3*8)
        for i in range(2):
            play = PLAY.unpack_from(shared, at + i*PLAY.size)
            self.assertEqual(play[:4], (0, NONE, 0, 0))
            self.assertEqual(play[6], NONE)
            self.assertEqual(play[8], 2 - i)

    def test_driver_cycles_and_bad_ranges(self):
        source = directory(raw(10, [
            (b"View", b"top", view([], [], drivers=[b"top"])),
            (b"MatAnim", b"a", word(5) + bytes(20) + string(b"b") + bytes(8)),
            (b"MatAnim", b"b", word(5) + bytes(20) + string(b"a") + bytes(8)),
        ]))
        rig = Rig(source, section=b"top")
        with self.assertRaisesRegex(ValueError, "cyclic animation"):
            rig.section_tracks(b"top")
        with self.assertRaisesRegex(ValueError, "cyclic material"):
            rig.material_animation(b"a")
        with self.assertRaises(ValueError):
            FrameFilter(low=2, high=1).encode()

    def test_animation_stage_and_frame_validation(self):
        rig = scene()
        for channel in (MaterialKeys(b"base", 2, TEXTURE, ((b"diffuse", 0.),)),
                        MaterialKeys(b"overlay", 0, TEXTURE, ((b"", 3.), (b"diffuse", 2.))),
                        MaterialKeys(b"overlay", 0, TINT, ((0., 0., 0., float("nan"), 1.),))):
            with self.assertRaises(ValueError):
                rig.banks([b"source"], [(channel,)], [Play(0, ((0, 0.), (10, 1.)))])

    def test_nested_visibility_across_repeated_draws(self):
        rig = scene(groups=[
            (b"later", group([b"copy"], order=2.)),
            (b"inner", group([b"copy"], showing=False)),
            (b"outer", group([b"inner", b"source", b"bone"], order=-1.)),
        ])
        self.assertEqual(rig.draw_list()[0], (b"copy", b"source", b"copy"))
        geo = rig.banks().geometry
        _, _, ranges, draws, offset, *_ = GEOMETRY_HEADER.unpack_from(geo)
        self.assertEqual((ranges, draws), (1, 6))
        spans = geo[GEOMETRY_HEADER.size + ranges * RANGE.size:offset]
        self.assertEqual(list(SPAN.iter_unpack(spans)), [
            (0, 4, rig.nodes[b"outer"], 1),
            (0, 2, rig.nodes[b"inner"], 0),
            (4, 6, rig.nodes[b"later"], 1),
        ])

    def test_group_errors(self):
        rig = scene(groups=[(b"a", group([b"b"])), (b"b", group([b"a"]))])
        for roots in (None, [b"a"]):
            with self.assertRaisesRegex(ValueError, "cyclic draw"):
                rig.banks(roots)
        with self.assertRaisesRegex(ValueError, "unresolved drawable"):
            scene(groups=[(b"group", group([b"absent"]))]).banks()

    def test_section_first_parent_held_and_borrowed_draws(self):
        held = bytearray(mesh(legacy=True))
        held[56 + 36:56 + 40] = pack("<f", 9.)
        anim = (word(4) + bytes(12) + word(1) + b"\1" + bytes(20) + string(b"held") +
                word(0) + word(1) + pack("<4f", 1, 2, 3, 4) + string(b""))
        source = directory(raw(10, [
            (b"View", b"top", view([b"parent", b"child"], [b"held"], b"borrow")),
            (b"View", b"borrow", view([], [b"child", b"parent"])),
            (b"Mesh", b"held", bytes(held)),
            (b"Mesh", b"child", mesh(legacy=True)),
            (b"Mesh", b"parent", mesh(legacy=True, children=(b"child",))),
            (b"TransAnim", b"move", anim),
        ]))
        rig = Rig(source, section=b"top")
        self.assertEqual(rig.parents[rig.nodes[b"child"]], rig.nodes[b"parent"])
        self.assertEqual(rig.rest[rig.nodes[b"held"]][9], 9.)
        self.assertEqual(rig.animation(b"move")[0], ())
        self.assertEqual(rig.draw_list()[0], (b"child", b"parent", b"held"))

    def test_environment_switches(self):
        def env(showing, children):
            return word(1) + word(1) + bytes([showing]) + names(children) + bytes(16)

        source = directory(raw(10, [
            (b"View", b"top", view([b"lamp"], [b"first", b"branch", b"model"])),
            (b"View", b"branch", view([], [b"second"])),
            (b"Environ", b"first", env(1, [b"model"])),
            (b"Environ", b"second", env(0, [b"model"])),
            (b"Light", b"lamp", word(3) + word(8) + IDENTITY * 2 + bytes(17)),
            (b"Mesh", b"model", mesh(legacy=True)),
        ]))
        rig = Rig(source, section=b"top")
        self.assertEqual(rig.parents[rig.nodes[b"lamp"]], rig.nodes[b"top"])
        with self.assertRaisesRegex(ValueError, "unresolved lighting"):
            rig.banks()
        point = Light(b"lamp", 0, (1., 0., 0.), 12.)
        sun = Light(b"lamp", 1, (0., 0., 1.))
        lights = {b"first": Lighting((0., 0., 0.), (sun, point, sun)),
                  b"second": Lighting((.5, .5, .5), (sun,))}
        geo = rig.banks(overrides={b"base": [Material(flags=ENVIRON)]}, lighting=lights).geometry
        tag, length, ranges, draws, offset, _, _, _, count = GEOMETRY_HEADER.unpack_from(geo)
        self.assertEqual((tag, length, ranges, draws, count), (b"GXG3", len(geo), 1, 5, 2))
        at = GEOMETRY_HEADER.size + RANGE.size
        self.assertEqual((at, ENVIRONMENT.size), (76, 68))
        first, second = ENVIRONMENT.iter_unpack(geo[at:at + 136])
        self.assertEqual(first[3:5], (4, rig.nodes[b"lamp"]))
        self.assertEqual(first[7:10], (1., 0., 0.))
        self.assertEqual(first[-1], 12.)
        self.assertEqual(second[:5], (.5, .5, .5, 1, rig.nodes[b"lamp"]))
        self.assertEqual(second[7:10], (0., 0., 1.))
        self.assertEqual([DRAW.unpack_from(geo, offset + i*20)[4] for i in range(5)],
                         [3, 1, 3, 1, 1])
        spans = list(SPAN.iter_unpack(geo[at + 136:offset]))
        self.assertIn((2, 4, rig.nodes[b"second"], 0), spans)
        self.assertIn((2, 4, rig.nodes[b"branch"], 1), spans)
        self.assertIn((0, 2, rig.nodes[b"first"], 1), spans)

    def test_light_fields_and_selection(self):
        body = (word(9) + HEADER + word(9) + IDENTITY * 2 + bytes(13) +
                pack("<5fI", 1., .5, 0., 1., 3., 1) + bytes(26))
        _, _, sun = light_node(b"sun", body, 25)
        self.assertEqual(sun, Light(b"sun", 1, (1., .5, 0.), 3.))
        data = Lighting((0., 0., 0.), (sun,) * 4).encode({b"sun": 9})
        self.assertEqual(ENVIRONMENT.unpack(data)[3:7], (3, 9, 9, 9))
        with self.assertRaisesRegex(ValueError, "invalid environment"):
            Lighting((1., 0., 1.), (Light(b"sun", 0, sun.color, 0.),)).encode({b"sun": 9})
