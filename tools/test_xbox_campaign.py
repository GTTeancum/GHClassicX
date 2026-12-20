"""Career compilation checks using synthetic config trees and no filesystem."""

from unittest import TestCase, main

from xbox_campaign import campaign, payouts, prices
from xbox_catalog import Song


class Library:
    def __init__(self, game):
        self.game = game
        self.converted = []
        levels = ("easy", "medium", "hard", "expert")
        self.cash = ["cash", ["starting", 20],
                     ["star_awards", *[[d, 15, 10, 5] for d in levels]],
                     ["status_awards", *[[d, 30, 20] for d in levels]]]
        self.order = ["order", ["first", "a", ["b"]], ["last", "c", "d", "e"]]
        self.required = ["required_songs", *[[d, 2] if game == "gh1" else [d, 2, 3]
                                            for d in levels]]
        self.campaign = [self.order, self.required, self.cash]
        self.locale = [["song_header_first", "Opening"], ["song_header_last", "Finale"]]
        self.entries = [[s] for s in "abcdef"]
        self.store = [["song", ["f", ["price", 100]]], ["guitar", ["g", ["price", 760]]]]

    def compile(self, name, destination, price=0):
        self.converted.append(name)
        return Song(self.game, name, name, "", None, None, price=price)


class CampaignTest(TestCase):
    def test_order(self):
        ids = set()
        for game in ("gh1", "gh2", "gh80s", "gh2x"):
            lib = Library(game)
            result = campaign(lib, game, None)
            ids.add(result.tiers[0].songs[0].id)
            self.assertEqual(lib.converted, list("abcdef"))
            self.assertEqual([t.title for t in result.tiers], ["Opening", "Finale"])
            self.assertEqual([t.venue for t in result.tiers], ["first", "last"])
            self.assertEqual(result.playable, (1, 2, 2, 2))
            self.assertEqual(result.encores, game != "gh1")
            self.assertEqual(result.tiers[0].required, (2,) * 4)
            self.assertEqual(result.tiers[1].required, (2 if game == "gh1" else 3,) * 4)
            self.assertEqual(result.store[0].price, 100)
        self.assertEqual(len(ids), 4)

    def test_payouts(self):
        lib = Library("gh2")
        self.assertEqual(prices(lib.store), 860)
        start, stars, awards = payouts(lib.cash, 860, 5, 2)
        self.assertEqual(start, 20)
        self.assertEqual(stars[0], (0, 0, 20, 10, 5))
        self.assertEqual(stars[1:], ((0, 0, 15, 10, 5),) * 3)
        self.assertEqual(awards, ((25, 30, 30, 30), (0, 20, 20, 20)))
        for cost in (860, 861, 879, 880, 1575):
            start, stars, awards = payouts(lib.cash, cost, 5, 2)
            rows = [5 * sum(star) + sum(row[d] for row in awards)
                    for d, star in enumerate(stars)]
            self.assertEqual(len(set(rows)), 1)
            self.assertIn(sum(rows) + 3 * start, range(cost, cost + 20))

    def test_no_store_songs(self):
        lib = Library("gh80s")
        lib.store.pop(0)
        result = campaign(lib, "Sample", None)
        self.assertFalse(result.store)
        self.assertEqual(lib.converted, list("abcde"))

    def test_preflight(self):
        for invalid in ("missing", "duplicate", "price", "requirement", "locale"):
            lib = Library("gh2x")
            if invalid == "missing":
                lib.entries.pop()
            elif invalid == "duplicate":
                lib.order[2][-1] = "b"
            elif invalid == "price":
                lib.store[0][1][1][1] = -1
            elif invalid == "requirement":
                lib.required[4][-1] = 4
            else:
                lib.locale.pop()
            with self.assertRaises(ValueError):
                campaign(lib, "Sample", None)
            self.assertFalse(lib.converted)


if __name__ == "__main__":
    main()
