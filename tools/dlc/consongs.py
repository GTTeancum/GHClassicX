"""Rock Band 360 packages (CON/LIVE) as one pack: consongs.py <out.zip> <pack id> <pack name> <package>...
Their notes, sound and details are the packages' own; only a recording that is not locked is taken.
As GH2's own songs, the guitar and the bass have their own tracks and all else is one backing."""
import os, sys; HERE = os.path.dirname(os.path.abspath(__file__)).replace("\\", "/") + "/"
import json, re, struct, subprocess, tempfile, zipfile
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from scipy.ndimage import minimum_filter1d, uniform_filter1d
WORK = os.environ["DLC_WORK"].replace("\\", "/").rstrip("/") + "/"
# Where a song is played and by whom, which its package cannot say in GH2's names.
STAGE = {"everlong": ("theatre", "alterna1"), "alive": ("arena", "classic"), "spoonman": ("big", "metal1")}
BASS, LEFT, RIGHT = 2, 3, 4  # what song.exe is given: ..bgg
MIDDLE = .5  # of a track in the middle, what the game plays from each side
LOUD = -8.0  # LUFS: most of GH2's own songs, their channels at their levels, are from -6 to -9.5


def dta(text):
    """The lists of a .dta: words, numbers and lists"""
    at, out = [[]], None
    for q, w, p in re.findall(r'"([^"]*)"|([^\s()";]+)|([()])', re.sub(r"(?m);[^\"\n]*$", "", text)):
        if p == "(": at.append([])
        elif p == ")": out = at.pop(); at[-1].append(out)
        elif w:
            try: at[-1].append(float(w) if "." in w else int(w))
            except ValueError: at[-1].append(w.strip("'"))
        else: at[-1].append(q)
    return at[0]


def get(l, k): return next((x[1:] for x in l if isinstance(x, list) and x and x[0] == k), None)


def held(v, rate):
    """No sample past 1, by turning down for the moments that would be"""
    n = int(rate * .03) | 1; peak = np.abs(v).max(1); g = 1 / np.maximum(peak, 1)
    return v * uniform_filter1d(minimum_filter1d(g, n), n).astype("f4")[:, None], 20 * np.log10(g.min()), float((g < .99).mean())


def loud(mix, rate):
    """The backing, bass and guitar as loud as GH2's songs, together by one gain"""
    up = 0.0
    for _ in range(6):
        out, most = np.empty_like(mix), []
        for cs in ([0, 1], [BASS], [LEFT, RIGHT]): out[:, cs], *m = held(mix[:, cs] * np.float32(10 ** (up / 20)), rate); most.append(m)
        both = np.stack([out[:, a] + out[:, BASS] * np.float32(MIDDLE) + out[:, b] for a, b in ((0, LEFT), (1, RIGHT))], 1)
        said = subprocess.run(["ffmpeg", "-nostats", "-f", "f32le", "-ar", str(rate), "-ac", "2", "-i", "-", "-af", "ebur128", "-f", "null", "-"], input=both.astype("<f4").tobytes(), capture_output=True).stderr.decode()
        now = float(re.findall(r"I:\s+(-?[\d.]+) LUFS", said)[-1])
        if abs(now - LOUD) < .15: break
        up += LOUD - now
    return out, f"up {up:.1f} dB to {now} LUFS, together peaking at {20 * np.log10(np.abs(both).max()):.1f} dB, held (most dB, share of the time) " + ", ".join(f"{w} {a:.1f} {b:.1%}" for w, (a, b) in zip(("backing", "bass", "guitar"), most))


def convert(package):
    with tempfile.TemporaryDirectory(dir=WORK) as t:
        subprocess.run([sys.executable, "-I", HERE + "stfs.py", package, t], check=True, capture_output=True)
        d = dta(open(t + "/songs/songs.dta", encoding="latin1").read())[0]; song = get(d, "song"); path = get(song, "name")[0]; k = path.split("/")[-1]
        if not re.fullmatch(r"songs/([a-z0-9_]+)/\1", path): raise SystemExit(package + ": a song of no plain name")
        mogg = open(f"{t}/{path}.mogg", "rb").read(); kind, start = struct.unpack_from("<2I", mogg)
        if kind != 10 or mogg[start:start + 4] != b"OggS": raise SystemExit(k + ": its recording is locked")
        ogg = t + "/song.ogg"; open(ogg, "wb").write(mogg[start:]); raw = t + "/song.f32"
        probe = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "stream=channels,sample_rate", "-of", "json", ogg], check=True, capture_output=True, text=True)
        s = json.loads(probe.stdout)["streams"][0]; n, rate = s["channels"], int(s["sample_rate"])
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", ogg, "-f", "f32le", raw], check=True)
        pans, vols = get(song, "pans")[0], get(song, "vols")[0]
        if len(pans) != n or len(vols) != n: raise SystemExit(f"{k}: {n} channels, but {len(pans)} pans and {len(vols)} levels")
        parts = {x[0]: x[1] if isinstance(x[1], list) else [x[1]] for x in get(song, "tracks")[0] if len(x) > 1}; crowd = get(song, "crowd_channels") or []
        x = np.fromfile(raw, "<f4").reshape(-1, n); mix = np.zeros((len(x), 5), "f4")
        for c in range(n):
            if c in crowd: continue  # GH2's crowd is its own
            a = (max(-1.0, min(1.0, pans[c])) + 1) * np.pi / 4; l, r = (np.array([np.cos(a), np.sin(a)]) * 10 ** (vols[c] / 20)).astype("f4")
            if c in parts["bass"]: mix[:, BASS] += x[:, c] * (l + r) * np.float32(.5 / MIDDLE)  # as loud from the middle as it was from its sides
            else:
                g = c in parts["guitar"]; mix[:, LEFT if g else 0] += x[:, c] * l; mix[:, RIGHT if g else 1] += x[:, c] * r
        mix, level = loud(mix, rate); mix.astype("<f4").tofile(raw); slow = get(d, "anim_tempo")[0] == "kTempoSlow"
        out = f"{WORK}{ID}/songs/{k}"; os.makedirs(out, exist_ok=True)
        r = subprocess.run([HERE + "../../build/dlc/song.exe", f"{t}/{path}.mid", raw, "5", str(rate), "..bgg", out, f"{ID}_{k}", WORK + "blink.voc"] + ["calm"] * slow, capture_output=True, text=True)
        if r.returncode: raise SystemExit(k + ": " + r.stderr)
    venue, outfit = STAGE.get(k, ("theatre", "alterna1"))
    print(k, n, "channels at", rate, "|", level, "|", r.stdout.strip(), flush=True)
    return {"id": k, "name": get(d, "name")[0], "artist": get(d, "artist")[0], "files": f"songs/{k}",
            "audio": {"tracks": {"guitar": [2, 3], "bass": 4}, "pans": [-1.0, 1.0, -1.0, 1.0, 0.0], "vols": [0.0] * 5, "cores": [-1, -1, 1, 1, -1]},
            "practice_audio": {"tracks": {"bass": 0, "guitar": 1}, "pans": [0.0, 0.0], "vols": [0.0, 0.0], "cores": [-1, -1]},
            "preview": get(d, "preview"), "anim_tempo": {"kTempoSlow": "slow", "kTempoFast": "fast"}.get(get(d, "anim_tempo")[0], "medium"),
            "quickplay": {"outfit": outfit, "guitar": "sg", "venue": venue}, "band": {"bass": "metal_bass", "drums": "metal_drummer", "singer": "metal_singer"}}


def pretty(s): return " ".join(w[:1].upper() + w[1:] for w in s.replace("gtr", "guitar").replace("prechorus", "pre-chorus").replace("postchorus", "post-chorus").split("_"))


if __name__ == "__main__":
    OUT, ID, NAME = sys.argv[1:4]
    with ThreadPoolExecutor(3) as p: songs = list(p.map(convert, sys.argv[4:]))
    text = {a: pretty(b) for s in songs for a, b in (l.rstrip("\n").split("\t") for l in open(f"{WORK}{ID}/{s['files']}/sections.txt"))}
    j = {"format": 1, "id": ID, "name": NAME, "version": "1.0", "songs": songs, "setlists": [{"id": "set", "name": NAME, "songs": [s["id"] for s in songs]}], "text": text}
    with zipfile.ZipFile(OUT, "w", zipfile.ZIP_STORED) as z:
        z.writestr("pack.json", json.dumps(j, indent=2))
        for s in songs:
            for f in sorted(os.listdir(f"{WORK}{ID}/{s['files']}")):
                if not f.endswith(".txt"): z.write(f"{WORK}{ID}/{s['files']}/{f}", f"{s['files']}/{f}")
    print(OUT, os.path.getsize(OUT) >> 20, "MB")
