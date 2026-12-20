"""In-memory checks for the shop graph and its Xbox record layout."""

from dataclasses import replace
from struct import unpack_from
from types import SimpleNamespace
from unittest import TestCase, main

from xbox_flow import Flow, Link, Page, Player, Preset, song_shop
from xbox_catalog import Campaign, Tier, Song
from xbox_scenes import Cast
from xbox_lettering import Caption, PRELIT, menu_fields


class ShopTest(TestCase):
    def setUp(self):
        keys = ("browse", "confirm", "purchased", "owned", "insufficient", "empty")
        self.scenes = {k: (10 + i, 0, 48000, 24000) for i, k in enumerate(keys)}
        self.directory = SimpleNamespace(kinds={1: "menu", 2: 1, **{i: "menu" for i in range(10, 16)}})
        player = Player(0, "guitar", "easy", "gh2", (1, 2, 4, 8, 16), 32, 64, 50, 50,
                        .25, .5, 8, (.1, .1, -.1, -.1))
        preset = Preset("quickplay", (player,), (0, 1, .5, .1))
        pages = {
            "boot": Page("menu", (Link("press", "shop.browse", 1),
                                  Link("press", "list", 2), Link("press", "exit", 4)), 1, end=100),
            "list": Page("list", (Link("accept", "play"), Link("back", "boot")), preset="p"),
            "play": Page("play", tuple(Link("phase", "exit", event)
                                       for event in ("paused", "controller_lost", "results", "lost")),
                         preset="p"),
            "exit": Page("quit", ()),
        }
        pages.update(song_shop("shop", "boot", "gh2", self.scenes, (1, 2, 4, 8), owner=1))
        self.flow = Flow("boot", "gh2", pages, {"p": preset}, {("p", 0): 2}, {})

    def compile(self):
        return self.flow.compile(self.directory, [SimpleNamespace(game="gh2")], set(), 123)

    def test_coop_part_selection(self):
        base = self.flow.presets["p"]
        self.assertFalse(unpack_from("<I", base.encode(), 44)[0] & 128)
        lead = replace(base.players[0], part="coop_guitar", alternate_part=True)
        second = replace(lead, port=1, part="bass", difficulty="hard")
        coop = replace(base, mode="coop", players=(lead, second))
        data = coop.encode()
        self.assertEqual(len(data), 184)
        for offset in (44, 120):
            self.assertTrue(unpack_from("<I", data, offset)[0] & 128)
        with self.assertRaisesRegex(ValueError, "require co-op"):
            replace(base, players=(lead,)).encode()
        with self.assertRaisesRegex(ValueError, "separate instrument"):
            replace(coop, players=(lead, replace(second, part="guitar"))).encode()

    def test_authored_venues(self):
        def game(name):
            def song(key, stage):
                return Song(name, key, key, "", None, None, quickplay_venue=stage)
            tiers = tuple(Tier("Translated", (song(key, stage),), (), (), key)
                          for key, stage in (("a", "c"), ("b", ""), ("c", "b")))
            return Campaign(name, name, tiers, (), True, 0, (), (song("bonus", "c"),))

        games = [game("gh2"), game("gh2x")]
        songs = [s for g in games for s in (*[t.songs[0] for t in g.tiers], *g.store)]
        ids = {s.id for s in songs}
        self.assertEqual(len(ids), 8)
        self.directory.kinds.update({i: 1 for i in range(2, 8)})
        flow = replace(self.flow, routes={}, venues={
            ("p", "gh2"): dict(a=2, b=3, c=4), ("p", "gh2x"): dict(a=5, b=6, c=7)})
        data = flow.compile(self.directory, games, ids, 123)
        self.assertEqual(data[:4], b"GXU2")
        nodes, edges, presets, count = unpack_from("<4I", data, 24)
        offset = 44 + 36 * nodes + 24 * edges + 184 * presets
        self.assertEqual(count, 8)
        for i, song in enumerate(songs):
            a = 2 if i < 4 else 5
            expected = ((a+2, a, 3), (a+1, 0, 0), (a+1, 0, 0), (a+2, a, 3))[i % 4]
            self.assertEqual(unpack_from("<Q4I", data, offset + 24*i), (song.id, 0, *expected))
        career = replace(flow, presets={"p": replace(flow.presets["p"], mode="career")})
        routes = career.song_routes(games)
        self.assertEqual(len(routes), 6)
        self.assertEqual(routes["p", songs[0].id], (2, 0, 0))
        override = replace(flow, routes={("p", songs[0].id): 7})
        self.assertEqual(override.song_routes(games)["p", songs[0].id], (7, 0, 0))
        del flow.venues["p", "gh2"]["c"]
        with self.assertRaisesRegex(ValueError, "unresolved venue"):
            flow.compile(self.directory, games, ids, 123)

    def test_cast_survives_locked_venue(self):
        cast = Cast("lead", "axe", ("drums",))
        song = Song("gh1", "song", "Song", "", None, None, quickplay_venue="c", cast=cast)
        tiers = tuple(Tier(key, (song,) if key == "a" else (), (), (), key) for key in "abc")
        game = Campaign("gh1", "Game", tiers, (), False, 0, ())
        variants = {"a": {cast: 8}, "c": {cast: 9}}
        flow = replace(self.flow, routes={}, venues={("p", "gh1"): variants})
        self.assertEqual(flow.song_routes([game])["p", song.id], (9, 8, 3))
        variants["a"] = {Cast(band=cast.band): 10}
        with self.assertRaisesRegex(ValueError, "missing cast"):
            flow.song_routes([game])
        career = replace(flow, presets={"p": replace(flow.presets["p"], mode="career")})
        self.assertEqual(career.song_routes([game])["p", song.id], (10, 0, 0))

    def test_edges(self):
        data = self.compile()
        pages = list(self.flow.pages)
        start = 44 + 36 * len(pages)

        def edges(name):
            node = unpack_from("<9I", data, 44 + pages.index(name) * 36)
            self.assertEqual((node[0], node[1], node[-1]), (5, 1, 1))
            return [unpack_from("<6I", data, start + 24 * i)
                    for i in range(node[3], node[3] + node[4])]

        browse, confirm = edges("shop.browse"), edges("shop.confirm")
        self.assertEqual([e[3] for e in browse[1:3]], [14, 15])
        self.assertEqual([e[3] for e in browse[3:]], [0] * 4)
        self.assertEqual([e[3] for e in confirm[1:]], [0, 16, 0, 0])
        for links, choice in ((browse, "confirm"), (confirm, "purchased")):
            for j, key in enumerate(("empty", choice, "owned", "insufficient")):
                edge = links[-4 + j]
                self.assertEqual(edge[:3], (7 + j, 1, 1))
                self.assertEqual(pages[edge[-1]], "shop." + key)

    def test_reject_unconditional_or_wrong_port(self):
        original = self.flow.pages["shop.confirm"]
        for event, mask, port in (("press", 1, 1), ("owned", 1, 1), ("insufficient", 1, 1),
                                  ("empty", 1, 1), ("available", 1, 0), ("available", 0, 1)):
            link = Link(event, "shop.purchased", mask, port, "purchase")
            self.flow.pages["shop.confirm"] = replace(original, links=(link,))
            with self.assertRaisesRegex(ValueError, "store control"):
                self.compile()

    def test_fields(self):
        caption = Caption(0, 0, 0, 0, 0, 0, 1, 1, 0, 10, (1, 1, 1, 1))
        fields = [(key, 0, caption) for key in ("offer_title", "offer_artist", "price", "wallet",
                                                "offer_number", "offer_count", "shop_band")]
        data = menu_fields(fields, [SimpleNamespace(texture=0, flags=PRELIT)], 1, 1)
        self.assertEqual([unpack_from("<I", data, 16 + i * 64)[0] for i in range(len(fields))],
                         list(range(9, 16)))


if __name__ == "__main__":
    main()
