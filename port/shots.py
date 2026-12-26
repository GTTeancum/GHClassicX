"""Works out who each of GH2's camera shots shows and how near, for songs that say what they want seen (port/camera.c):
port/shots.py <folder of gh2.py and milo.py's modules> > port/shots.h. A shot that goes with the guitarist is the
guitarist's; any other is measured, from where it stands and looks to where each of the band begins."""
import re, struct, sys
import numpy as np
sys.path.insert(0, sys.argv[1])
import gh2, milo

VENUES = "battle small1 small2 big theatre fest arena stone".split()
WHO = "all guitar singer bass drums guitar_singer bass_singer bass_guitar".split()
START = {"singer": ("start_singer.way", "singer_start.way"), "bass": ("start_bassist.way", "bassist_start.way"),
         "drums": ("start_drummer.way", "drummer_start.way"), "guitar": ("start_guitarist0.way", "walk_center.way")}
TALL, HEAD = 72.0, 55.0  # of a player, and where one is looked at


def goes_with(body, o):  # what the camera is held to, after what it looks at
    def word():
        nonlocal o
        n, = struct.unpack_from("<I", body, o)
        o += 4 + n
        return body[o - n:o].decode("latin1")
    try:
        o += 20
        n, = struct.unpack_from("<I", body, o)
        o += 4
        for _ in range(n if n < 8 else 0): o += 4; word(); word()
        o += 4
        return word() + word()
    except struct.error: return ""


def places(body):
    out, o = [], 0
    while o + 52 <= len(body):
        m = np.frombuffer(body, "<f4", 12, o)
        if np.isfinite(m).all() and abs(m[:9]).max() < 1.05:
            r = m[:9].reshape(3, 3)
            if abs(r @ r.T - np.eye(3)).max() < 2e-3 and abs(m[9:]).max() < 1e5:
                out.append((struct.unpack_from("<f", body, o - 4)[0], r, m[9:], goes_with(body, o + 48)))
                o += 48
                continue
        o += 1
    return out


def seen(frame, at):  # how far from the middle (1 is the edge) and how much of the picture's height; nobody behind it
    fov, r, p, _ = frame
    v = r @ (at + (0, 0, HEAD) - p)
    if v[1] < 20: return 9, 0
    half = np.tan(fov / 2)
    return max(abs(v[0]) / v[1] / half / (4 / 3), abs(v[2]) / v[1] / half), TALL / v[1] / half / 2


print("// Made by port/shots.py: GH2's shots for each kind of picture, the best first.")
print("static const struct { const char* venue; const char* shots[CAMERA_KINDS][4]; } table[] = {")
for venue in VENUES:
    chars = milo.parse(gh2.read(f"world/{venue}/gen/{venue}_chars.milo_ps2"))
    stand = dict(zip((n for _, n in chars.entries), chars.bodies))
    at = {w: np.frombuffer(stand[n], "<f4", 3, 90 + 36) for w, names in START.items() for n in names if n in stand}
    kinds = {}
    scene = milo.parse(gh2.read(f"world/{venue}/gen/{venue}.milo_ps2"))
    for (cls, name), body in zip(scene.entries, scene.bodies):
        if cls != "CamShot": continue
        said = [m[1].decode() for m in re.finditer(rb"[\x02-\x30]\0\0\0([A-Za-z_][\w .\-/]{1,46})", body)]
        says = dict(zip(said, said[1:]))
        if re.match(r"(?i)intro|win|lose|encore|lighter|.*explode", name) or re.search(r"x\d|horse", name): continue
        special = re.search(rb"\x07\0\0\0special\0\0\0\0(.)\0\0\0", body, re.S)
        if special and special[1] != b"\0": continue
        frames = places(body)
        if not frames: continue
        near = {"far": 0, "near": 1, "closeup": 2, "behind": 3}.get(says.get("distance"), 1)
        goes = any("guitarist0" in f[3] or "spot_neck" in f[3] for f in frames)
        show = lambda who, how, score: kinds.setdefault((WHO.index(who), how), []).append((score, name))
        if goes:
            show("guitar", near, 1 + (says.get("solo") == "only"))
            continue
        for word in ("singer", "bass", "drummer"):
            if word in name: show({"drummer": "drums"}.get(word, word), 1, 9)
        size = {w: np.mean([seen(f, p) for f in frames], axis=0) for w, p in at.items()}
        there = {w for w, (off, _) in size.items() if off < .95}
        for w in there:
            off, big = size[w]
            if off < .5 and big > .28: show(w, 3 if near == 3 else 2 if big > .7 else 1, big * (1 - off))
        for pair, both in (("guitar_singer", "guitar singer"), ("bass_singer", "bass singer"), ("bass_guitar", "bass guitar")):
            if set(both.split()) <= there and "drums" not in there or set(both.split()) == there:
                show(pair, 3 if near == 3 else 1, min(size[w][1] for w in both.split()))
        if near == 3 or len(there) >= 3: show("all", near, len(there) + min((size[w][1] for w in there), default=0))
    print(f'    {{"{venue}", {{')
    for w, who in enumerate(WHO):
        for how in range(4):
            best = sorted(kinds.get((w, how), []), reverse=True)[:4]
            if best: print(f"        [{w * 4 + how}] = {{" + ", ".join(f'"{n}"' for _, n in best) + f"}}, // {who} {'far near close behind'.split()[how]}")
    print("    }},")
print("};")
