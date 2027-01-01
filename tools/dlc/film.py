"""A film the game can play, for a pack's "movies": film.py <any video> <out.pss> [--seconds n]

It comes out as the PS2's films are: 640 x 448 MPEG-2 at no more than 8 megabits, 48 kHz sound as it is, in packs of 16 KB.
It is made for a 4:3 screen, or for a 16:9 one when the picture is wide; any other shape gets black beside or above it. In the pack.json:

    "movies": [{"id": "making", "name": "The Making Of", "file": "movies/making.pss"}]

The pack's films stand in Options, Bonus Material, under those of the shop, and need not be bought."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path

PACK, RATE = 0x4000, 1_200_000  # bytes a second the packs are stamped with
TIMES = 90000
VIDEO_AHEAD = 0.5  # seconds the stream runs before its time


def stamp(mark, t):
    t = int(t) & (1 << 33) - 1
    return bytes([mark << 4 | (t >> 29 & 14) | 1, t >> 22 & 255, (t >> 14 & 254) | 1, t >> 7 & 255, (t << 1 & 254) | 1])


def pack_head(t):
    t = max(0, int(t))
    v = 1 << 46 | (t >> 30 & 7) << 43 | 1 << 42 | (t >> 15 & 0x7fff) << 27 | 1 << 26 | (t & 0x7fff) << 11 | 1 << 10 | 1
    return b"\0\0\1\xba" + v.to_bytes(6, "big") + ((RATE // 50) << 2 | 3).to_bytes(3, "big") + b"\xf8"


def packet(kind, body, when=None):
    head = b"\x81\x80\x05" + stamp(2, when) if when is not None else b"\x81\x00\x00"
    return b"\0\0\1" + bytes([kind]) + (len(head) + len(body)).to_bytes(2, "big") + head + body


def padding(n):
    return b"\0\0\1\xbe" + (n - 6).to_bytes(2, "big") + b"\xff" * (n - 6)


def filled(head, parts):
    data = head + b"".join(parts)
    left = PACK - len(data)
    assert left == 0 or left >= 6, left
    return data + (padding(left) if left else b"")


def pictures(video):
    """Where each picture's part of the stream begins, and when it is shown, in pictures."""
    at, out, base, most, groups = 0, [], 0, -1, 0
    for m in re.finditer(rb"\x00\x00\x01([\x00\xb3\xb8])", video):
        if m[1] != b"\0":
            groups = groups or m.start() + 1
            if m[1] == b"\xb8":
                base += most + 1
                most = -1
            continue
        n = video[m.end()] << 2 | video[m.end() + 1] >> 6
        most = max(most, n)
        out.append(((groups - 1) if groups else m.start(), base + n))
        groups = 0
    return out


def sound(pcm):
    """The heading, then 512 bytes of the left and 512 of the right in turn."""
    import array
    a = array.array("h", pcm)
    out = bytearray(b"SShd" + b"".join(v.to_bytes(4, "little") for v in (24, 1, 48000, 2, 512, 0xffffffff, 0xffffffff)))
    a.extend([0] * (-len(a) % 512))
    out += b"SSbd" + (len(a) * 2).to_bytes(4, "little")
    for i in range(0, len(a), 512):
        out += a[i:i + 512:2].tobytes() + a[i + 1:i + 512:2].tobytes()
    return bytes(out)


def mux(video, pcm, out, rate):
    marks, heard = pictures(video), sound(pcm)
    v = s = nth = 0
    first = TIMES
    head_sound = 40
    with open(out, "wb") as f:
        n = 0
        while v < len(video) or s < len(heard):
            time = n * PACK / RATE
            n += 1
            head = pack_head(first + (time - VIDEO_AHEAD) * TIMES)
            room = PACK - len(head)
            # Whichever is further behind its own time goes next.
            sound_at = max(0, s - head_sound) / 192000
            while nth < len(marks) and marks[nth][0] < v:
                nth += 1
            video_at = (marks[min(nth, len(marks) - 1)][1]) / rate
            if s < len(heard) and (v >= len(video) or sound_at <= video_at):
                body = heard[s:s + (room - 14 - 4)]
                whole = len(body) == room - 18
                if not whole and room - 18 - len(body) < 6:
                    body = body[:-8]
                f.write(filled(head, [packet(0xbd, b"\xff\xa0\0\0" + body, first + sound_at * TIMES)]))
                s += len(body)
            else:
                when = None
                if nth < len(marks) and marks[nth][0] < v + room - 14:
                    when = first + marks[nth][1] / rate * TIMES
                    if marks[nth][0] > v:  # its stamp is for a picture that begins in it: begin there
                        part = video[v:marks[nth][0]]
                        if len(part) + 9 + 6 + 20 < room:
                            rest = room - len(part) - 9
                            body = video[v + len(part):v + len(part) + rest - 14]
                            if len(body) == rest - 14 or rest - 14 - len(body) >= 6:
                                f.write(filled(head, [packet(0xe0, part), packet(0xe0, body, when)]))
                                v += len(part) + len(body)
                                continue
                        when = None
                size = room - (14 if when is not None else 9)
                body = video[v:v + size]
                if 0 < size - len(body) < 6:
                    body = body[:-8]
                f.write(filled(head, [packet(0xe0, body, when)]))
                v += len(body)
        f.write(filled(b"\0\0\1\xb9", []))


def make(source, out, seconds=None):
    """Every kind of picture the game's player knows, at the source's own rate where there is one for it."""
    probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=r_frame_rate", "-of", "csv=p=0", str(source)],
                           capture_output=True, text=True, check=True).stdout.strip().strip(",")
    up, down = (int(x) for x in probe.split("/"))
    known = {"24000/1001": 23.976, "24": 24, "25": 25, "30000/1001": 29.97, "30": 30, "50": 50, "60000/1001": 59.94, "60": 60}
    name, rate = min(known.items(), key=lambda k: abs(k[1] - up / down))
    if rate > 31:  # twice the pictures is twice the work for the console
        name, rate = {"50": ("25", 25), "60000/1001": ("30000/1001", 29.97), "60": ("30", 30)}[name]
    a, _, b = name.partition("/")
    limit = ["-t", str(seconds)] if seconds else []
    # 640 x 448 is shown 4:3, so a dot is not square there.
    wide, tall = (int(x) for x in (lambda s: s.split("x"))(subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height", "-of", "csv=s=x:p=0", str(source)],
                                                                          capture_output=True, text=True, check=True).stdout.strip().strip("x")))
    screen = "16/9" if wide / tall > 1.55 else "4/3"
    shape = (f"scale='if(gt(dar,{screen}),640,2*trunc(640*dar/({screen})/2))':'if(gt(dar,{screen}),2*trunc(448*({screen})/dar/2),448)':flags=lanczos,setsar=1,pad=640:448:-1:-1,setdar={screen}")
    with tempfile.TemporaryDirectory(dir=Path(out).resolve().parent) as t:
        m2v, raw = Path(t, "v.m2v"), Path(t, "a.raw")
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(source), *limit, "-map", "0:v:0", "-vf", shape, "-r", name, "-c:v", "mpeg2video", "-pix_fmt", "yuv420p",
                        "-b:v", "6500k", "-maxrate", "8000k", "-bufsize", "1835k", "-g", "15", "-bf", "2", "-flags", "+cgop", "-sc_threshold", "1000000000", str(m2v)], check=True)
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-i", str(source), *limit, "-filter_complex",
                        "[1:a:0]aresample=48000[a]" if has_sound(source) else "[0:a]atrim=duration=1[a]", "-map", "[a]", "-ac", "2", "-ar", "48000", "-f", "s16le", str(raw)], check=True)
        mux(m2v.read_bytes(), raw.read_bytes(), out, int(a) / int(b or 1))


def has_sound(source):
    return bool(subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries", "stream=index", "-of", "csv=p=0", str(source)], capture_output=True, text=True).stdout.strip())


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("source")
    p.add_argument("out")
    p.add_argument("--seconds", type=float)
    a = p.parse_args()
    make(a.source, a.out, a.seconds)
    print(a.out, Path(a.out).stat().st_size >> 10, "KB")
