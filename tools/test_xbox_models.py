"""Cast resolution checks on made-up scenes and config trees. No game data."""

from struct import pack, unpack_from
from types import SimpleNamespace
from unittest import TestCase, main

from test_xbox_milo import HEADER, IDENTITY, group, material, mesh, names, raw, string, view, word
from test_xbox_songs import binary
from xbox_geometry import DRAW
from xbox_milo import MARK, Rig, directory
from xbox_models import (Finish, Models, SOCKET, anchor, character_lods, character_roots,
                         inverse, markers, multiply)
from xbox_scenes import Cast
from xbox_songs import SongLibrary, song_cast

OLD = word(0) + string(b"") + bytes(1)  # Object header before the 360's note
SHIFT = (1., 0., 0., 0., 1., 0., 0., 0., 1., 5., 6., 7.)
TURN = (0., 1., 0., -1., 0., 0., 0., 0., 1., 2., 3., 4.)


def floats(m):
    return pack("<12f", *m)


def trans(local=IDENTITY, parent=b"", header=HEADER):
    return word(9) + header + local + local + bytes(9) + string(parent)


def drawn(paint=b"base", parent=b"", header=HEADER, local=IDENTITY, showing=1):
    """A Mesh 28 of one triangle."""
    return (word(28) + header + word(9) + local * 2 + bytes(9) + string(parent) +
            word(3) + bytes([showing]) + bytes(20) + string(paint) + string(b"") + bytes(9) +
            word(3) + IDENTITY * 3 + pack("<I3H", 1, 0, 1, 2) + word(0) + bytes(4))


def picture(revision=10, embedded=True, header=HEADER, source=b""):
    bitmap = pack("<BBIBHHH19x", 1, 4, 8, 0, 4, 4, 2) + bytes([2, 3, 0, 1, 4, 5, 6, 7])
    return (word(revision) + (header if revision == 10 else b"") + pack("<III", 4, 4, 4) +
            string(source) + bytes(9) + (bitmap if embedded else b""))


def character(new, lods=(b"lod0.grp", b"lod1.grp"), shadow=b"shadow.grp", kind=b"BandCharacter", proxy=b""):
    body = word(1) if kind == b"BandCharacter" else b""
    body += word(10 if new else 9) + word(9 if new else 8) + word(17 if new else 16)
    body += b"" if new else OLD
    body += word(1) + bytes(52) + word(0) + string(proxy) + names((b"other.milo",)) + word(0)
    body += string(b"") * 2 + (HEADER if new else b"")
    body += word(4) + bytes(8) + word(3) + bytes(21) + word(9) + IDENTITY * 2 + bytes(9) + string(b"")
    body += string(b"env") + (b"" if new else string(b"start") * 3)
    body += word(len(lods)) + b"".join(bytes(4) + string(n) for n in lods) + string(shadow)
    return kind, b"actor", body + bytes(9)


def packed(root, objects):
    data = word(25) + b"".join(map(string, root[:2])) + bytes(8) + word(len(objects))
    data += b"".join(string(k) + string(n) for k, n, _ in objects)
    return data + root[2] + MARK + b"".join(body + MARK for *_, body in objects)


def actor():
    return packed(character(True), [
        (b"Trans", SOCKET, trans(floats(TURN))),
        (b"Mesh", b"far.mesh", drawn()), (b"Mesh", b"near.mesh", drawn()),
        (b"Mesh", b"shade.mesh", drawn()), (b"Mesh", b"hat.mesh", drawn(showing=0)),
        (b"Group", b"lod0.grp", group((b"near.mesh",))), (b"Group", b"lod1.grp", group((b"far.mesh",))),
        (b"Group", b"shadow.grp", group((b"shade.mesh",))),
        (b"Mat", b"base", material(b"")), (b"Tex", b"diffuse", picture())])


def axe():
    return packed((b"RndDir", b"axe", b"x"), [
        (b"Trans", SOCKET, trans(floats(SHIFT))),
        (b"Mesh", b"guitar.mesh", drawn(parent=SOCKET)),
        (b"Mesh", b"shade.mesh", drawn()), (b"Group", b"shadow.grp", group((b"shade.mesh",))),
        (b"Mat", b"base", material(b"")), (b"Mat", b"red.mat", material(b"")),
        (b"Tex", b"diffuse", picture())])


GUITARS = [["sg", ["type", "guitar"],
            ["skins", ["worn", ["outfit", "body"], ["mat", "red.mat"]],
                      ["plain", ["outfit", "other"], ["mat", "base"]]]]]
CAST = Cast("lead_a", "sg", ("rock_singer",))


class Files:
    """An archive's interface over in-memory files."""

    def __init__(self, files=()):
        self.entries = {k.lower(): v for k, v in dict(files).items()}
        self.reads = []

    def read(self, path):
        self.reads.append(path.lower())
        return self.entries[path.lower()]

    def directory(self, path):
        return directory(self.read(path))


def release(game, guitars=GUITARS, extra=None):
    folder, suffix = ("ng", "milo_xbox") if game == "gh2x" else ("og", "milo_ps2")
    files = {f"char/{n}/{folder}/gen/{n}.{suffix}": actor() for n in ("lead_a", "rock_singer")}
    files |= {f"char/{folder}/guitars/gen/{n}.{suffix}": axe() for n in ("body", "other")}
    files["config/gen/guitars.dtb"] = binary(guitars)
    return Models(Files(files | (extra or {})), game)


def legacy(guitars, scenes=("guitar_sg",)):
    files = {f"charsys/guitars/gen/{n}.rnd_ps2": b"" for n in scenes}
    return Models(Files(files | {"config/gen/guitars.dtb": binary(guitars)}), "gh1")


class ModelTest(TestCase):
    def close(self, a, b):
        self.assertEqual(len(a), len(b))
        for x, y in zip(a, b):
            self.assertAlmostEqual(x, y, places=5)

    def test_release_paths(self):
        for game in ("gh2", "gh80s"):
            models = release(game)
            self.assertEqual(models.character("Lead_A"), "char/Lead_A/og/gen/Lead_A.milo_ps2")
            self.assertEqual(models.guitar("sg"), Finish("char/og/guitars/gen/body.milo_ps2", "red.mat"))
        models = release("gh2x")
        self.assertEqual(models.character("lead_a"), "char/lead_a/ng/gen/lead_a.milo_xbox")
        self.assertEqual(models.guitar("sg", "plain"), Finish("char/ng/guitars/gen/other.milo_xbox", "base"))
        models = Models(Files({"charsys/m/gen/m.rnd_ps2": b""}), "gh1")
        self.assertEqual(models.character("m"), "charsys/m/gen/m.rnd_ps2")
        for name in ("", "../m", "absent"):
            with self.assertRaises(ValueError):
                models.character(name)

    def test_guitar_errors(self):
        models = release("gh2")
        for args, message in ((("none",), "one gh2 guitar"), (("sg", "gold"), "no finish")):
            with self.assertRaisesRegex(ValueError, message):
                models.guitar(*args)
        lost = [["sg", ["skins", ["a", ["outfit", "gone"], ["mat", "m"]]]]]
        with self.assertRaisesRegex(ValueError, "missing guitar model"):
            release("gh2", lost).guitar("sg")

    def test_legacy_guitar(self):
        path = "charsys/guitars/gen/guitar_sg.rnd_ps2"
        own = [["gibson_sg", ["price", 5], ["skins", ["cherry", ["file", "charsys/guitars/guitar_sg.rnd"],
                                                      ["paint", "cherry.mat"]]]]]
        for name in ("gibson_sg", "sg"):
            self.assertEqual(legacy(own).guitar(name), Finish(path, "cherry.mat"))
        shared = [["sg", ["model", "guitar_sg"], ["skins", ["cherry", ["paint", "cherry.mat"]]]]]
        self.assertEqual(legacy(shared).guitar("gibson_sg"), Finish(path, "cherry.mat"))
        for skin, message in ((["a", "guitar_sg", "guitar_fv"], "ambiguous"), (["a", "nothing"], "no model"),
                              (["a", "guitar_sg", "red.tex"], "replaces a texture")):
            with self.assertRaisesRegex(ValueError, message):
                legacy([["sg", ["skins", skin]]], ("guitar_sg", "guitar_fv")).guitar("sg")

    def test_matrix(self):
        self.close(multiply(TURN, inverse(TURN)), (1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0))
        self.close(multiply(SHIFT, TURN)[9:], (-6 + 2, 5 + 3, 7 + 4))

    def test_anchor(self):
        rig = Rig(directory(packed((b"RndDir", b"x", b"x"), [
            (b"Trans", b"base", trans(floats(SHIFT))), (b"Trans", SOCKET, trans(floats(TURN), b"base")),
            (b"Trans", b"loose", trans(floats(SHIFT)))])))
        socket = multiply(TURN, SHIFT)
        anchor(rig)
        local = lambda n: rig.rest[rig.nodes[n]]
        self.close(multiply(local(SOCKET), local(b"base")), (1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0))
        self.close(multiply(local(b"loose"), socket), SHIFT)
        with self.assertRaisesRegex(ValueError, "no socket"):
            anchor(rig, b"none")

    def test_character_lods(self):
        for new in (False, True):
            for kind in (b"Character", b"BandCharacter"):
                source = SimpleNamespace(version=25 if new else 24, root=character(new, kind=kind))
                self.assertEqual(character_lods(source), ((b"lod0.grp", b"lod1.grp"), b"shadow.grp"))
            source = SimpleNamespace(version=25 if new else 24, root=character(new, proxy=b"x.milo"))
            with self.assertRaisesRegex(ValueError, "proxy"):
                character_lods(source)

    def test_character_roots(self):
        self.assertEqual(set(character_roots(Rig(directory(actor())))), {b"lod0.grp", b"hat.mesh"})
        old = Rig(directory(raw(10, [
            *((b"Mesh", n, mesh(legacy=True)) for n in (b"skin", b"eyes", b"far", b"stray")),
            (b"View", b"lod0.view", view((), (b"skin",))), (b"View", b"lod1.view", view((), (b"far",))),
            (b"View", b"top.view", view((), (b"lod0.view", b"lod1.view", b"skin", b"eyes")))])))
        self.assertEqual(character_roots(old), (b"lod0.view", b"eyes"))

    def test_markers(self):
        def way(flags, at):
            return (word(3) + HEADER + word(3) + bytes(21) + word(9) + IDENTITY + floats(at) +
                    bytes(9) + string(b"dir") + word(flags) + names(()) + names(()))
        source = directory(raw(25, [(b"Waypoint", b"a.way", way(1, SHIFT)), (b"Waypoint", b"b.way", way(4 | 8, TURN)),
                                    (b"Waypoint", b"c.way", way(512, TURN))]))
        nodes, roles = markers(source, ("rock_singer", "metal_keyboard"))
        self.assertEqual(roles, {b"lead": b"a.way", b"band0": b"b.way", b"band1": b"b.way"})
        self.assertEqual((nodes[b"a.way"].local, nodes[b"a.way"].parent), (SHIFT, b""))
        self.assertEqual(markers(source, (), 2)[1], {b"lead": b"c.way"})
        for member, message in (("metal_drummer", "no mark"), ("dancer", "stage position")):
            with self.assertRaisesRegex(ValueError, message):
                markers(source, (member,))
        room = directory(raw(10, [(b"Mesh", n, mesh(legacy=True)) for n in (
            b"stage_spot_01.mesh", b"stage_spot_02.mesh", b"walk_spot_01.mesh")]))
        self.assertEqual(markers(room, ("female_singer", "metal_bass")),
                         ({}, {b"lead": b"walk_spot_01.mesh", b"band0": b"stage_spot_01.mesh",
                               b"band1": b"stage_spot_02.mesh"}))

    def test_mount(self):
        for game in ("gh2", "gh2x"):
            models = release(game)
            stage = Rig(directory(packed((b"WorldDir", b"room", b"x"), [
                (b"Trans", b"front", trans()), (b"Trans", b"back", trans())])))
            maps = models.mount(CAST, stage, {b"lead": b"front", b"band0": b"back"})
            self.assertEqual(set(maps), {b"lead", b"guitar", b"band0"})
            hand = maps[b"lead"][SOCKET]
            self.assertEqual(stage.parents[stage.nodes[b"guitar"]], hand)
            # The guitar's own socket coincides with the performer's.
            self.close(stage.rest[maps[b"guitar"][SOCKET]], (1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0))
            self.close(stage.rest[hand], TURN)
            banks = stage.banks([b"lead", b"guitar", b"band0"])
            _, _, _, count, offset = unpack_from("<4s4I", banks.geometry)
            draws = [DRAW.unpack_from(banks.geometry, offset + i * DRAW.size) for i in range(count)]
            shown = {(d[1], d[4]) for d in draws}
            self.assertEqual(shown, {(maps[r][n], s) for r in (b"lead", b"band0")
                                     for n, s in ((b"near.mesh", 1), (b"hat.mesh", 0))} |
                             {(maps[b"guitar"][b"guitar.mesh"], 1)})
            self.assertIn((b"guitar", b"red.mat"), banks.materials)
            # A second scene shares the parsed rigs.
            reads = len(models.archive.reads)
            models.resolve(CAST)
            self.assertEqual(len(models.archive.reads), reads)

    def test_missing_finish_material(self):
        bad = [["sg", ["skins", ["a", ["outfit", "body"], ["mat", "none.mat"]]]]]
        with self.assertRaisesRegex(ValueError, "no material"):
            release("gh2", bad).resolve(CAST)

    def test_external_texture(self):
        files = Files({"charsys/textures/gen/a.bmp_ps2": b"one", "charsys/m/gen/b.bmp_ps2": b"two"})
        read = Models(files, "gh1")._bitmap("charsys/m/gen/m.rnd_ps2")
        self.assertEqual((read(b"../textures/a.bmp"), read(b"b.bmp")), (b"one", b"two"))
        with self.assertRaisesRegex(ValueError, "one texture"):
            read(b"c.bmp")

    def test_defaults(self):
        boot = binary([["screen", (0x11, ["game", "set_song", "s"]),
                        ["enter", (0x11, ["game", "set_character", "punk", "TRUE"])]]])
        models = release("gh2", extra={"config/gen/gh2.dtb": binary([["default_band", "a_singer", "a_bass"]]),
                                       "ui/gen/main.dtb": boot})
        self.assertEqual(song_cast([["quickplay", ["guitar", "sg"]]], "gh2", models),
                         Cast("punk", "sg", ("a_singer", "a_bass")))
        # An authored empty band is an instrumental, not a missing one.
        self.assertEqual(song_cast([["band"], ["quickplay", ["character_outfit", "lead_a"]]], "gh2", models),
                         Cast("lead_a"))
        with self.assertRaisesRegex(ValueError, "no band"):
            song_cast([["quickplay", ["character", "a"]]], "gh1", Models(Files(), "gh1"))

    def test_bad_cast_stops_before_conversion(self):
        library = SongLibrary.__new__(SongLibrary)
        library.game, library.models = "gh2", release("gh2")
        library.entries = [["tune", ["song", ["midi_file", "a.mid"]], ["band", "lost_singer"],
                            ["quickplay", ["character_outfit", "lead_a"], ["guitar", "sg"]]]]
        with self.assertRaisesRegex(ValueError, "cannot cast gh2/tune: missing gh2 character lost_singer"):
            library.compile("tune", None)


if __name__ == "__main__":
    main()
