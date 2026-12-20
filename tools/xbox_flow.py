"""Compile resolved screen links, player rules and stage choices into GXU2."""

from dataclasses import dataclass, field
from math import isfinite
from struct import pack, pack_into
from zlib import crc32

from xbox_highway import CameraBox
from xbox_scenes import Cast


KINDS = ("menu", "list", "play", "overlay", "quit", "shop")
OFFER_EVENTS = ("empty", "available", "owned", "insufficient")
EVENTS = ("press", "timeout", "accept", "back", "phase", "locked", "disconnected") + OFFER_EVENTS
OFFER_ACTIONS = ("previous_offer", "next_offer", "purchase")
ACTIONS = ("none", "campaign", "band", "profile", "turn", "resume", "restart", "buy", "jump",
           "clear", "append", "backspace", "name_band", "name_profile") + OFFER_ACTIONS
PHASES = ("idle", "playing", "paused", "controller_lost", "practice_end", "results", "lost")
MODES = ("career", "quickplay", "practice", "faceoff", "pro_faceoff", "coop")
PARTS = ("guitar", "coop_guitar", "rhythm", "bass")
ENGINES = ("gh1", "gh2")
LEVELS = ("easy", "medium", "hard", "expert")


@dataclass(frozen=True)
class Player:
    port: int
    part: str
    difficulty: str
    engine: str
    frets: tuple
    star: int
    strum: int
    head: int
    tail: int
    gain: float
    activation: float
    measures: float
    crowd: tuple
    sync_samples: int = 0
    speed: int = 0
    length: int = 0
    release_ms: int = 0
    strum_limit: bool = False
    overlap: bool = True
    joypad: bool = True
    left: bool = False
    mute: bool = True
    audible: bool = False
    hold_whammy: bool = False
    alternate_part: bool = False  # permit the other chart on the same co-op stem

    def encode(self):
        flags = (self.strum_limit, self.overlap, self.joypad, self.left, self.mute,
                 self.audible, self.hold_whammy, self.alternate_part)
        if (self.port not in range(4) or len(self.frets) != 5 or not all(self.frets) or
                not self.head or not self.tail or not 0 <= self.release_ms <= 500 or
                not 0 < self.gain <= 1 or not 0 < self.activation <= 1 or
                not 0 < self.measures <= 65535 or len(self.crowd) != 4 or
                not all(map(isfinite, self.crowd)) or
                (self.speed and not 43 <= self.speed <= 500) or
                (self.length and not 50 <= self.length <= 500)):
            raise ValueError("invalid player controls or scoring")
        return pack("<4IiI12H7f", PARTS.index(self.part), LEVELS.index(self.difficulty),
                    ENGINES.index(self.engine), sum(int(v) << i for i, v in enumerate(flags)),
                    self.sync_samples, self.port, *self.frets, self.star, self.strum, self.speed,
                    self.length, self.head, self.tail, self.release_ms, self.gain,
                    self.activation, self.measures, *self.crowd)


@dataclass(frozen=True)
class Preset:
    mode: str
    players: tuple[Player, ...]
    meter: tuple
    rate: tuple = (1, 1)
    easy: int = 43
    hard: int = 60
    no_fail: bool = False
    all_access: bool = False

    def encode(self):
        mode = MODES.index(self.mode)
        if (len(self.players) != (2 if mode >= 3 else 1) or
                len({p.port for p in self.players}) != len(self.players) or
                len(self.rate) != 2 or min(self.rate) <= 0 or
                not 43 <= self.easy <= 500 or not 43 <= self.hard <= 500 or
                not all(map(isfinite, self.meter))):
            raise ValueError("inconsistent setup")
        low, high, initial, lose = self.meter
        if self.mode in ("career", "quickplay", "coop"):
            if not low < lose <= initial <= high:
                raise ValueError("invalid crowd range")
            for p in self.players:
                hit, power, miss, passed = p.crowd
                if not all(0 < n <= high - low for n in (hit, power, -miss, -passed)):
                    raise ValueError("invalid crowd adjustment")
        if self.mode == "coop" and sum(p.part in PARTS[:2] for p in self.players) != 1:
            raise ValueError("co-op needs separate instrument planes")
        if self.mode != "coop" and any(p.alternate_part for p in self.players):
            raise ValueError("alternate parts require co-op")
        data = pack("<II4H4f", mode, int(self.no_fail) | (int(self.all_access) << 1),
                    *self.rate, self.easy, self.hard, *self.meter)
        return data + b"".join(p.encode() for p in self.players) + bytes(76 * (2 - len(self.players)))


@dataclass(frozen=True)
class Link:
    event: str
    target: str
    value: int | str = 0
    port: int = 0
    action: str = "none"
    argument: int = 0


@dataclass(frozen=True)
class Page:
    kind: str
    links: tuple[Link, ...]
    scene: int = 0
    preset: str = ""  # Shop pages select a wallet by engine name.
    owner: int = 0
    # Menu clock in 48 kHz units. A loop at end holds the last pose.
    begin: int = 0
    end: int = 0
    loop: int = 0


@dataclass(frozen=True)
class Overlay:
    group: tuple
    camera: CameraBox


def song_shop(prefix, back, engine, scenes, controls, owner=0):
    """Build a song shop from authored (scene, begin, end, loop) timelines."""
    accept, cancel, previous, following = controls
    if (not prefix or owner not in range(4) or engine not in ENGINES or
            any(not 0 < mask <= 65535 for mask in controls) or
            any(a & b for i, a in enumerate(controls) for b in controls[i+1:])):
        raise ValueError("invalid shop owner, engine or controls")
    names = {key: f"{prefix}.{key}" for key in ("browse", "confirm", "purchased", "owned",
                                               "insufficient", "empty")}
    pages = {}

    def page(key, *links):
        scene, begin, end, loop = scenes[key]
        pages[names[key]] = Page("shop", links, scene, engine, owner, begin, end, loop)

    def select(target, action="none"):
        return (Link(event, names[target if event == "available" else event], accept, owner,
                     action if event == "available" else "none") for event in OFFER_EVENTS)

    browse = names["browse"]
    page("browse", Link("press", back, cancel, owner),
         Link("press", browse, previous, owner, "previous_offer"),
         Link("press", browse, following, owner, "next_offer"), *select("confirm"))
    page("confirm", Link("press", browse, cancel, owner), *select("purchased", "purchase"))
    for key in ("purchased", "owned", "insufficient", "empty"):
        page(key, Link("press", browse, cancel | accept, owner))
    return pages


@dataclass(frozen=True)
class Flow:
    boot: str
    campaign: str
    pages: dict[str, Page]
    presets: dict[str, Preset]
    routes: dict[tuple[str, int], int]  # (preset, song ID or zero for default) -> scene
    overlays: dict[tuple[int, int], Overlay]  # (panel ID, venue scene) -> template
    venues: dict[tuple[str, str], dict[str, int | dict[Cast, int]]] = field(default_factory=dict)

    def song_routes(self, campaigns):
        """Resolve (preset, release) venue maps using original, untranslated symbols."""
        result = {key: (scene, 0, 0) for key, scene in self.routes.items()}
        games = {c.game: c for c in campaigns}
        for (preset, game), scenes in self.venues.items():
            if preset not in self.presets or game not in games:
                raise ValueError("unknown preset or release in venue map")
            mode = self.presets[preset].mode
            campaign = games[game]
            tiers = {t.venue: i for i, t in enumerate(campaign.tiers)}
            if not tiers or "" in tiers or len(tiers) != len(campaign.tiers):
                raise ValueError(f"missing or ambiguous venue in {game}")
            groups = [(t.venue, t.songs) for t in campaign.tiers]
            if mode != "career":
                groups.append((campaign.tiers[0].venue, campaign.store + campaign.extras))
            for home, entries in groups:
                for song in entries:
                    key = preset, song.id
                    if key in self.routes:
                        continue
                    wanted = (song.quickplay_venue if mode == "quickplay" else "") or home
                    if wanted not in tiers or not scenes.get(wanted) or not scenes.get(home):
                        raise ValueError(f"unresolved venue for {game}/{song.symbol}: {wanted} or {home}")
                    # One-based tier so zero still denotes an unconditional route.
                    gated = wanted != home and tiers[wanted] >= 2
                    cast = song.cast if mode == "quickplay" else Cast(band=song.cast.band)

                    def scene_for(venue):
                        variants = scenes[venue]
                        if isinstance(variants, int):
                            return variants
                        if not variants.get(cast):
                            raise ValueError(f"missing cast for {game}/{song.symbol} at {venue}")
                        return variants[cast]

                    result[key] = (scene_for(wanted), scene_for(home) if gated else 0,
                                   tiers[wanted] + 1 if gated else 0)
        return result

    def compile(self, directory, campaigns, songs, catalog_crc):
        games = [c.game for c in campaigns]
        pages = {name: i for i, name in enumerate(self.pages)}
        setups = {name: i for i, name in enumerate(self.presets)}
        choices = self.song_routes(campaigns)
        if self.pages[self.boot].kind != "menu" or not setups or not choices:
            raise ValueError("missing startup menu or song configuration")
        nodes, edges, routes, layers = (bytearray() for _ in range(4))
        for (name, song), (scene, fallback, tier) in choices.items():
            seats = len(self.presets[name].players)
            if ((song and song not in songs) or not scene or directory.kinds.get(scene) != seats or
                    (fallback and directory.kinds.get(fallback) != seats)):
                raise ValueError(f"unresolved song or incompatible venue for {name}")
            routes.extend(pack("<Q4I", song, setups[name], scene, fallback, tier))
        for (panel, scene), overlay in self.overlays.items():
            first, count = overlay.group
            if (not panel or directory.kinds.get(scene) not in (1, 2) or count <= 0 or
                    first < 0 or first + count > len(directory.rigid[scene]) or
                    not all(directory.rigid[scene][first:first+count])):
                raise ValueError("invalid overlay group")
            layers.extend(pack("<4I", panel, scene, first, count))
            layers.extend(overlay.camera.encode(directory.nodes[scene]))
        for name, page in self.pages.items():
            kind = page.kind
            if page.owner not in range(4) or (not page.links) != (kind == "quit"):
                raise ValueError(f"invalid focus or links on {name}")
            if kind in ("menu", "shop") and (directory.kinds.get(page.scene) != "menu" or
                                   not page.begin <= page.loop <= page.end or page.begin >= page.end):
                raise ValueError(f"missing scene or invalid timeline on {name}")
            preset = setups[page.preset] if kind in ("play", "list") else 0
            if kind == "shop":
                preset = ENGINES.index(page.preset)
            if kind == "play":
                if not any(p == page.preset for p, _ in choices):
                    raise ValueError(f"no venue for {name}")
                mode = self.presets[page.preset].mode
                required = {"paused", "controller_lost", "practice_end" if mode == "practice" else "results"}
                if mode in ("career", "coop") or (mode == "quickplay" and not self.presets[page.preset].no_fail):
                    required.add("lost")
                if not required <= {link.value for link in page.links if link.event == "phase"}:
                    raise ValueError(f"unhandled session state on {name}")
            if kind == "list" and not {"accept", "back"} <= {link.event for link in page.links}:
                raise ValueError(f"incomplete setlist controls on {name}")
            nodes.extend(pack("<9I", KINDS.index(kind), preset, page.scene, len(edges) // 24,
                              len(page.links), page.begin, page.end, page.loop, page.owner))
            for link in page.links:
                value = PHASES.index(link.value) if link.event == "phase" else link.value
                if link.event in OFFER_EVENTS or link.action in OFFER_ACTIONS:
                    if (kind != "shop" or link.port != page.owner or not 0 < value <= 65535 or
                            (link.action == "purchase" and link.event != "available") or
                            (link.action in ("previous_offer", "next_offer") and link.event != "press")):
                        raise ValueError(f"invalid store control on {name}")
                if (link.port not in range(4) or link.target not in pages or
                        (link.action == "buy" and (kind != "menu" or link.event != "press" or link.port != page.owner or
                                                   not 0 <= link.argument < 131072)) or
                        (link.event == "press" and not 0 < value <= 65535) or
                        (link.event in ("accept", "back", "locked") and kind != "list") or
                        (kind == "play" and (link.event != "phase" or link.value in ("playing", "idle"))) or
                        (link.event == "phase" and kind not in ("play", "overlay")) or
                        (kind == "overlay" and self.pages[link.target].kind == "play" and
                         link.action not in ("resume", "restart")) or
                        (link.action in ("turn", "jump") and (kind != "list" or link.target != name)) or
                        (link.action in ("campaign", "turn") and link.argument not in range(len(games))) or
                        (link.action in ("band", "name_band", "profile") and not 0 <= link.argument < 8) or
                        (link.action == "name_profile" and not 1 <= link.argument <= 7) or
                        (link.action == "append" and (not 32 <= link.argument <= 0x10ffff or
                                                      0xd800 <= link.argument <= 0xdfff)) or
                        (link.action in ("resume", "restart") and
                         (kind != "overlay" or self.pages[link.target].kind != "play"))):
                    raise ValueError(f"invalid navigation on {name}")
                edges.extend(pack("<6I", EVENTS.index(link.event), value, link.port,
                                  ACTIONS.index(link.action), link.argument, pages[link.target]))
        # Follow overlays separately for every possible resident venue.
        reached, pending = set(), [(self.boot, 0)]
        while pending:
            name, scene = pending.pop()
            if (name, scene) in reached:
                continue
            reached.add((name, scene))
            page = self.pages[name]
            if page.kind == "overlay" and (page.scene, scene) not in self.overlays:
                raise ValueError(f"unresolved panel {name} for venue {scene}")
            targets = [scene] if page.kind == "overlay" else [0]
            if page.kind == "play":
                targets = {v for (p, _), route in choices.items() if p == page.preset
                           for v in route[:2] if v}
            pending.extend((link.target, v) for link in page.links for v in targets)
        if not {"list", "play", "quit"} <= {self.pages[n].kind for n, _ in reached}:
            raise ValueError("incomplete startup navigation")
        raw = bytearray(pack("<4s10I", b"GXU2", 0, 0, catalog_crc, pages[self.boot],
                             games.index(self.campaign), len(pages), len(edges) // 24,
                             len(setups), len(choices), len(self.overlays)))
        raw.extend(nodes)
        raw.extend(edges)
        for preset in self.presets.values():
            raw.extend(preset.encode())
        raw.extend(routes)
        raw.extend(layers)
        pack_into("<I", raw, 4, len(raw))
        pack_into("<I", raw, 8, crc32(raw))
        return bytes(raw)
