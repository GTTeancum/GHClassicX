"""Resolve authored cast symbols into each release's character and guitar scenes.

Paths and draw rules mirror src/gh1/{install,rig,venues}.cpp, src/gh2x/models.cpp
and src/content/band.h. Nothing here lists a disc's contents: every symbol is
checked against the release's own archive and configuration.
"""

from dataclasses import dataclass, replace
import posixpath

from inventory import decode_dtb
from xbox_dtb import Config, field, value
from xbox_geometry import Reader
from xbox_milo import Node, Rig, read_node


# What a guitar and the hands' places on it hang from, in every release.
SOCKET = b"bone_pos_guitar.mesh"
BODY = b"guitar.mesh"
IDENTITY = (1., 0., 0., 0., 1., 0., 0., 0., 1., 0., 0., 0.)

# A performer's place goes by what its name holds (GameConfig::OnChangeChars).
# Each has GH2's Waypoint flag and GH1's stage spot.
PLACES = (("singer", 4, 1), ("keyboard", 8, 1), ("bass", 16, 2), ("drummer", 32, 3))
LEAD, LEAD_VERSUS = 1, 512


def multiply(a, b):
    """Row vectors, as authored: a and then b."""
    out = [sum(a[3*i + k] * b[3*k + j] for k in range(3)) for i in range(4) for j in range(3)]
    return tuple(v + (b[i] if i >= 9 else 0.) for i, v in enumerate(out))


def inverse(m):
    a, b, c, d, e, f, g, h, i = m[:9]
    det = a*(e*i - f*h) - b*(d*i - f*g) + c*(d*h - e*g)
    if not det:
        raise ValueError("singular guitar socket")
    turn = tuple(v / det for v in (e*i - f*h, c*h - b*i, b*f - c*e,
                                   f*g - d*i, a*i - c*g, c*d - a*f,
                                   d*h - e*g, b*g - a*h, a*e - b*d))
    return turn + tuple(-sum(m[9 + k] * turn[3*k + j] for k in range(3)) for j in range(3))


def anchor(rig, socket=SOCKET):
    """Move a prop's roots so its own socket lands on the performer's."""
    if socket not in rig.nodes:
        raise ValueError("guitar has no socket")
    legacy = rig.source.version == 10
    roots = [name for name in rig.nodes if not rig.objects[name].parent]
    # A GH1 object under no parent is placed by its stored world transform.
    placed = {name: rig.objects[name].world if legacy else rig.objects[name].local for name in roots}
    at, name = IDENTITY, socket
    while True:
        obj = rig.objects[name]
        at = multiply(at, placed.get(name, obj.local))
        if name in placed:
            break
        name = obj.parent
    back = inverse(at)
    for name in roots:
        local = IDENTITY if name == socket else multiply(placed[name], back)
        rig.objects[name] = replace(rig.objects[name], local=local)
        if name in rig.meshes:
            rig.meshes[name] = rig.objects[name]
        rig.rest[rig.nodes[name]] = local


def character_lods(source):
    """Read a character directory's (LOD groups, shadow group), nearest first."""
    kind, _, body = source.root
    if kind not in (b"Character", b"BandCharacter"):
        raise ValueError(f"expected a character directory, found {kind!r}")
    new = source.version == 25
    r = Reader(body)

    def expect(what, revision):
        found = r.word()
        if found != revision:
            raise ValueError(f"unsupported {what} revision {found}")

    if kind == b"BandCharacter":
        expect("BandCharacter", 1)
    expect("Character", 10 if new else 9)
    expect("RndDir", 9 if new else 8)
    expect("ObjectDir", 17 if new else 16)
    # The Object block moved behind the viewports between these revisions.
    if not new:
        r.object_header(source.version)
    r.take(52 * r.word())  # editor viewports
    r.word()
    if r.string():
        raise ValueError("character directory is a proxy")
    r.names()
    if r.word():
        raise ValueError("character directory holds inlined proxies")
    r.string()
    r.string()
    if new:
        r.object_header(source.version)
    expect("Anim", 4)
    r.take(8)
    expect("Draw", 3)
    r.take(21)
    expect("Trans", 9)
    read_node(r, False)
    r.string()  # environment
    if not new:
        for _ in range(3):
            r.string()  # editor test events
    lods = []
    for _ in range(r.word()):
        r.take(4)  # smallest screen size
        lods.append(r.string())
    return tuple(lods), r.string()


def legacy_views(rig):
    """GH1's (nearest LOD, top) Views."""
    views = [name for name in rig.groups if (b"View", name) in rig.source.objects]
    near = [name for name in views if name.startswith(b"lod0")]
    top = [name for name in views if name.startswith(b"top")]
    if not top:
        raise ValueError("GH1 character has no top view")
    # Of several, src/gh1/rig.cpp takes the last in directory order.
    return near[-1] if near else None, top[-1]


def character_roots(rig):
    """The nearest LOD and everything drawn beside it. Shadows are a separate pass."""
    drawable = rig.groups | rig.meshes
    if rig.source.version == 10:
        near, top = legacy_views(rig)
        roots = [near] if near else []
        held = set(rig.draw_list((near,))[0]) if near else set()
        # GH1 drew the LOD view, then the top view's own pieces in order.
        roots.extend(name for name in rig.groups[top].draws
                     if name in drawable and name not in held and not name.startswith(b"lod"))
    else:
        lods, shadow = character_lods(rig.source)
        lods = tuple(filter(None, lods))
        listed = {name for group in rig.groups.values() for name in group.draws}
        hidden = {*lods[1:], shadow}
        if lods and lods[0] not in rig.groups:
            raise ValueError(f"missing character LOD {lods[0]!r}")
        if listed.intersection(lods):
            raise ValueError("nested character LOD group")
        roots = sorted((name for name in drawable if name not in hidden and name not in listed),
                       key=lambda name: drawable[name].draw_order)
    if not roots:
        raise ValueError("character draws nothing")
    return tuple(roots)


def guitar_roots(rig):
    drawable = rig.groups | rig.meshes
    if rig.source.version == 10:
        order = []
        for name in rig.groups:
            if (b"View", name) in rig.source.objects:
                order.extend(rig.draw_list((name,))[0])
        roots = [name for name in dict.fromkeys(order) if not name.startswith((b"spot_", b"bone_"))]
        # The strings are a sheet seen through between them, over the body.
        roots.sort(key=lambda name: b"strings" in name or b"fire" in name)
    else:
        listed = {name for group in rig.groups.values() for name in group.draws}
        roots = sorted((name for name in drawable if name not in listed and
                        not (name in rig.groups and b"shadow" in name)),
                       key=lambda name: drawable[name].draw_order)
    if not roots:
        raise ValueError("guitar draws nothing")
    return tuple(roots)


def waypoints(source):
    """Performer marks in a GH2 venue's characters directory, as {name: (world, flags)}."""
    result = {}
    for (kind, name), body in source.objects.items():
        if kind != b"Waypoint":
            continue
        r = Reader(body)
        if r.word() != 3:
            raise ValueError("unsupported Waypoint revision")
        r.object_header(source.version)
        if r.word() != 3:
            raise ValueError("expected Waypoint Draw 3")
        r.take(21)
        if r.word() != 9:
            raise ValueError("expected Waypoint Trans 9")
        result[name] = read_node(r, False)[0].world, r.word()
    return result


def markers(source, band, players=1):
    """Place a cast on its stage: (nodes to add to the venue rig, {role: node}).

    GH1's marks are meshes of the room, already nodes there. GH2's are
    Waypoints of a directory beside it, added as nodes of their own.
    """
    if players not in (1, 2):
        raise ValueError("invalid player count")
    legacy = source.version == 10
    marks = {} if legacy else waypoints(source)

    def find(flag, spot):
        if legacy:
            if (b"Mesh", spot) not in source.objects:
                raise ValueError(f"venue has no mark {spot!r}")
            return spot
        for name, (_, flags) in marks.items():
            if flags & flag:
                return name
        raise ValueError(f"venue has no mark for performer flag {flag}")

    walk = b"walk_spot_01.mesh"
    if legacy and players == 2 and (b"Mesh", b"walk_spot_02.mesh") in source.objects:
        walk = b"walk_spot_02.mesh"
    roles = {b"lead": find(LEAD if players == 1 else LEAD_VERSUS, walk)}
    for i, member in enumerate(band):
        place = [(flag, spot) for part, flag, spot in PLACES if part in member.lower()]
        if len(place) != 1:
            raise ValueError(f"no single stage position for {member}")
        flag, spot = place[0]
        roles[f"band{i}".encode()] = find(flag, b"stage_spot_%02d.mesh" % spot)
    nodes = {name: Node(marks[name][0], marks[name][0], 0, b"", 0, b"")
             for name in dict.fromkeys(roles.values()) if name in marks}
    return nodes, roles


@dataclass(frozen=True)
class Finish:
    path: str
    material: str = ""


def words(node):
    if isinstance(node, str):
        yield node
    elif isinstance(node, list):
        for child in node:
            yield from words(child)


def body(name):
    """GH1 songs and its guitar list name a body with or without its maker."""
    return name.casefold().removeprefix("gibson_")


class Models:
    """One release's model lookup. Rigs are read once and shared between scenes."""

    def __init__(self, archive, game):
        self.archive = archive
        self.game = game
        self.rigs = {}
        self.listed = None

    def _exists(self, path):
        return path.lower() in self.archive.entries

    def character(self, name):
        if not name or "/" in name or "\\" in name:
            raise ValueError(f"invalid character {name!r}")
        path = (f"charsys/{name}/gen/{name}.rnd_ps2" if self.game == "gh1" else
                f"char/{name}/ng/gen/{name}.milo_xbox" if self.game == "gh2x" else
                f"char/{name}/og/gen/{name}.milo_ps2")
        if not self._exists(path):
            raise ValueError(f"missing {self.game} character {name}: {path}")
        return path

    def _guitar_path(self, scene):
        return (f"charsys/guitars/gen/{scene}.rnd_ps2" if self.game == "gh1" else
                f"char/ng/guitars/gen/{scene}.milo_xbox" if self.game == "gh2x" else
                f"char/og/guitars/gen/{scene}.milo_ps2")

    def guitar(self, name, finish=""):
        """Resolve a guitar in the named finish, or the first its release lists."""
        if self.listed is None:
            self.listed = Config(self.archive.read).load("config/guitars.dta")
        key = body if self.game == "gh1" else str.casefold
        found = [g for g in self.listed if isinstance(g, list) and g and
                 isinstance(g[0], str) and key(g[0]) == key(name)]
        if len(found) != 1:
            raise ValueError(f"expected one {self.game} guitar named {name!r}")
        skins = [s for s in (field(found[0], "skins")[1:]) if isinstance(s, list) and s]
        if finish:
            skins = [s for s in skins if s[0] == finish]
        if not skins:
            raise ValueError(f"no finish {finish!r} for guitar {name}")
        skin = skins[0]
        if self.game != "gh1":
            scene, material = value(skin, "outfit"), value(skin, "mat")
            if not all(isinstance(v, str) and v for v in (scene, material)):
                raise ValueError(f"invalid finish {skin[0]} for guitar {name}")
            path = self._guitar_path(scene)
            if not self._exists(path):
                raise ValueError(f"missing guitar model {path}")
            return Finish(path, material)
        # GH1's finish names its scene and material without GH2's fixed keys.
        # Accept only what identifies one scene in the release's own folder,
        # looking at the finish first and then at the guitar it belongs to.
        shared = [n for n in found[0][1:] if not (isinstance(n, list) and n and n[0] == "skins")]
        materials = []
        for scope in (skin, shared):
            names = list(words(scope))
            for word in names:
                if word.lower().endswith((".tex", ".bmp", ".bmp_ps2")):
                    raise ValueError(f"finish {skin[0]} replaces a texture: {word}")
            materials = materials or list(dict.fromkeys(w for w in names if w.lower().endswith(".mat")))
            paths = {}
            for word in names:
                stem = posixpath.basename(word).split(".")[0]
                path = self._guitar_path(stem)
                if stem and not word.lower().endswith(".mat") and self._exists(path):
                    paths[path.lower()] = path
            if len(paths) > 1 or len(materials) > 1:
                raise ValueError(f"ambiguous model for guitar {name} in {skin[0]}")
            if paths:
                return Finish(*paths.values(), *materials)
        raise ValueError(f"no model named by guitar {name} in {skin[0]}")

    def check(self, cast):
        """Reject an unusable cast before any recording is converted."""
        if not cast.outfit or not cast.guitar:
            raise ValueError("song has no guitarist or guitar")
        self.character(cast.outfit)
        self.guitar(cast.guitar)
        for member in cast.band:
            self.character(member)

    def _bitmap(self, scene):
        """Textures kept outside a scene are named from its source folder."""
        folder = posixpath.dirname(posixpath.dirname(scene))
        suffix = "_xbox" if self.game == "gh2x" else "_ps2"

        def read(source):
            name = source.decode("latin-1").replace("\\", "/")
            paths = []
            for start in (folder, ""):
                head, tail = posixpath.split(posixpath.normpath(posixpath.join(start, name)))
                path = posixpath.join(head, "gen", tail + suffix)
                if self._exists(path) and path not in paths:
                    paths.append(path)
            if len(paths) != 1:
                raise ValueError(f"expected one texture for {name!r} of {scene}")
            return self.archive.read(paths[0])
        return read

    def _load(self, kind, finish):
        key = kind, finish
        if key in self.rigs:
            return self.rigs[key]
        rig = Rig(self.archive.directory(finish.path))
        rig.external = self._bitmap(finish.path)
        if kind == "guitar":
            anchor(rig)
            material = finish.material.encode("latin-1")
            if material:
                if (b"Mat", material) not in rig.source.objects:
                    raise ValueError(f"{finish.path} has no material {finish.material}")
                if BODY not in rig.meshes:
                    raise ValueError(f"{finish.path} has no {BODY.decode()} to paint")
                rig.meshes[BODY] = rig.objects[BODY] = replace(rig.meshes[BODY], material=material)
            roots = guitar_roots(rig)
        else:
            roots = character_roots(rig)
        self.rigs[key] = rig, roots, 0.
        return self.rigs[key]

    def resolve(self, cast):
        """Return the model table Cast.mount expects."""
        models = {}
        if cast.outfit:
            models["outfit", cast.outfit] = self._load("character", Finish(self.character(cast.outfit)))
        if cast.guitar:
            models["guitar", cast.guitar] = self._load("guitar", self.guitar(cast.guitar))
        for member in cast.band:
            models["band", member] = self._load("character", Finish(self.character(member)))
        return models

    def mount(self, cast, stage, roles):
        """Put a cast on an assembled venue rig. Return each role's bone map."""
        return cast.mount(stage, self.resolve(cast), roles, hand=SOCKET if cast.guitar else None)

    # Songs may leave out their cast. Both defaults are read only when one does.
    def default_band(self):
        if self.game == "gh1":
            raise ValueError("GH1 song has no band")
        _, (_, nodes), _ = decode_dtb(self.archive.read("config/gen/gh2.dtb"))
        rows = [v for kind, v in nodes if kind == 0x10 and v and v[0] == (5, "default_band")]
        if len(rows) != 1 or len(rows[0]) < 2 or any(kind != 5 for kind, _ in rows[0]):
            raise ValueError("invalid default band")
        return tuple(name for _, name in rows[0][1:])

    def boot_outfit(self):
        """The first {game set_character <outfit>} the release runs."""
        ui = "ghui" if self.game == "gh1" else "ui"
        pending = [(0x10, Config(self.archive.read, typed=True).load(f"{ui}/main.dta"))]
        while pending:
            kind, node = pending.pop()
            if kind not in (0x10, 0x11, 0x13):
                continue
            if node[:2] == [(5, "game"), (5, "set_character")] and len(node) > 2 and node[2][0] == 5:
                return node[2][1]
            pending.extend(reversed(node))
        raise ValueError("release has no starting guitarist")
