"""In-memory checks for the shop graph and its Xbox record layout."""

from dataclasses import replace
from struct import unpack_from
from types import SimpleNamespace
from unittest import TestCase, main

from xbox_flow import Flow, Link, Page, Player, Preset, song_shop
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
