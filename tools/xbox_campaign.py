"""Compile the release's career and store into the native Xbox song catalog."""

from contextlib import closing
from math import floor

from inventory import open_volume, release_of
from xbox_catalog import Campaign, Tier, build, executable, private
from xbox_dtb import field, value
from xbox_songs import SongLibrary


def number(n):
    if type(n) is not int or not 0 <= n <= 0xffffffff:
        raise ValueError(f"invalid career amount or count {n!r}")
    return n


def prices(node):
    if not isinstance(node, list) or not node:
        return 0
    if node[0] == "price":
        if len(node) != 2:
            raise ValueError("invalid store price")
        return number(node[1])
    return sum(map(prices, node))


def rows(parent, name):
    # The reference indexes the four rows in disc order, Easy through Expert.
    table = field(parent, name)[1:]
    if len(table) != 4 or any(not isinstance(row, list) or len(row) < 2 for row in table):
        raise ValueError(f"invalid difficulty rows for {name}")
    return tuple(tuple(map(number, row[1:])) for row in table)


def payouts(cash, cost, songs, venues):
    """Mirror src/content/payouts.cpp before transposing the venue awards."""
    starting = number(value(cash, "starting", 0))
    stars = rows(cash, "star_awards")
    status = rows(cash, "status_awards")
    if any(len(row) not in (3, 5) for row in stars) or len(status[1]) != venues:
        raise ValueError("unexpected career reward table dimensions")
    # Three-entry tables start with the three-star award.
    base = (0,) * (5 - len(stars[1])) + stars[1]
    per_song, per_tour = sum(base), sum(status[1])
    remaining = cost - 3 * starting
    if remaining <= 0 or not per_song or not per_tour or not songs:
        raise ValueError("cannot balance career rewards against store prices")
    target = (remaining + 19) // 20 * 5
    if 4 * target + 3 * starting > 0xffffffff:
        raise ValueError("career earnings exceed the native wallet")

    def scaled(weights, ratio, nearest=False):
        return tuple(5 * floor(w * ratio / 5 + (0.5 if nearest else 0)) for w in weights)

    easy = scaled(base, target / (songs * per_song))
    regular = scaled(base, target / (songs * per_song + per_tour), True)
    left = target - songs * sum(regular)
    if left < 0:
        raise ValueError("rounded star awards exceed the store budget")
    awards = list(scaled(status[1], left / per_tour))
    last = next((i for i in reversed(range(venues)) if awards[i]), None)
    if last is None and left:
        raise ValueError("no nonzero venue award for payout remainder")
    if last is not None:
        awards[last] += left - sum(awards)
    easy_first = target - songs * sum(easy)
    by_venue = tuple((easy_first if i == 0 else 0, n, n, n) for i, n in enumerate(awards))
    return starting, (easy, regular, regular, regular), by_venue


def symbol(item):
    key = item[0] if isinstance(item, list) and item else item
    if not isinstance(key, str) or not key:
        raise ValueError("missing campaign song or venue name")
    return key


def campaign(library, title, destination):
    """Validate the complete order and prices before converting any recordings."""
    order = field(library.campaign, "order")[1:]
    if len(order) < 2 or any(not isinstance(t, list) or len(t) < 2 for t in order):
        raise ValueError("invalid career order")
    count = len(order)
    required = rows(library.campaign, "required_songs")
    if any(len(row) > 2 for row in required):
        raise ValueError("unsupported venue requirement table")
    seen = set()

    def song(item):
        name = symbol(item)
        if name.casefold() in seen:
            raise ValueError(f"duplicate setlist song {name}")
        field(library.entries, name)
        seen.add(name.casefold())
        return name

    plan = []
    for i, group in enumerate(order):
        label = value(library.locale, "song_header_" + symbol(group))
        if not isinstance(label, str) or not label:
            raise ValueError("empty career tier heading")
        names = tuple(map(song, group[1:]))
        needs = tuple(row[-1 if i == count - 1 else 0] for row in required)
        if any(not 1 <= n <= len(names) for d, n in enumerate(needs) if d or i < count - 1):
            raise ValueError(f"impossible completion count for {label}")
        plan.append((label, names, needs))
    starting, stars, awards = payouts(field(library.campaign, "cash"), prices(library.store),
                                      len(seen), count)
    bonus = field(library.store, "song", False)
    store = []
    for item in (bonus or [])[1:]:
        if not isinstance(item, list):
            raise ValueError("missing store offer")
        store.append((song(item), number(value(item, "price"))))
    if len(seen) > 65535:
        raise ValueError("campaign exceeds the native setlist limit")
    tiers = tuple(Tier(label, tuple(library.compile(name, destination) for name in names),
                       needs, awards[i], symbol(order[i])) for i, (label, names, needs) in enumerate(plan))
    songs = tuple(library.compile(name, destination, price) for name, price in store)
    return Campaign(library.game, title, tiers, (count - 1, count, count, count),
                    library.game != "gh1", starting, stars, songs)


def install(sources, workspace, destination, scenes, flow):
    """Sources are ordered (image, game identifier, display title) triples."""
    executable()
    workspace = private(workspace)
    destination = private(destination)
    if (destination.exists() or destination.is_relative_to(workspace) or
            workspace.is_relative_to(destination)):
        raise ValueError("installation must be new and separate from conversion workspace")
    if not 1 <= len(sources) <= 4 or len({game for _, game, _ in sources}) != len(sources):
        raise ValueError("expected distinct campaign releases")
    campaigns = []
    for image, game, title in sources:
        with closing(open_volume(private(image))) as volume:
            release = release_of(volume.serial)
            if not release or release["game"] != game:
                raise ValueError(f"unexpected release for {game}")
            campaigns.append(campaign(SongLibrary(volume, game), title, workspace))
    return build(campaigns, destination, scenes, flow)
