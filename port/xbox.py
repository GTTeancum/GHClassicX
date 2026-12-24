"""Copy builds to the test Xbox, start them and read back results over its debug monitor.

    port/xbox.py status | put <file> [name] | launch [name.xbe] | get <name> <out>
                 | ls [folder] | shot <out.png> | picture <out.png> | steer <button or {script}>... | reboot | where

Writes only inside F:\\GHClassicX.
"""
import bisect
import re
import socket
import struct
import sys
import time
import zlib
from pathlib import Path

HOST = ("10.0.0.231", 731)
HOME = "F:\\GHClassicX"


class Console:
    def __init__(self, timeout=10):
        self.s = socket.create_connection(HOST, timeout=timeout)
        self.s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.r = self.s.makefile("rb")
        self.line()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        try:
            self.s.sendall(b"bye\r\n")
        except OSError:
            pass
        self.r.close()
        self.s.close()

    def line(self):
        text = self.r.readline()
        if not text:
            raise EOFError("the Xbox closed the connection")
        return text.decode("latin-1").rstrip("\r\n")

    def ask(self, text, allow=()):
        self.s.sendall(text.encode("latin-1") + b"\r\n")
        head = self.line()
        if not head.startswith("2") and head[:3] not in allow:
            raise ValueError(f"{text}: {head}")
        return head

    def rows(self, text):
        self.ask(text)
        out = []
        while (row := self.line()) != ".":
            out.append(row)
        return out

    def put(self, source, name):
        size = Path(source).stat().st_size
        self.ask(f'sendfile name="{inside(name)}" length=0x{size:x}')
        self.s.settimeout(120)
        with open(source, "rb") as f:
            while data := f.read(1 << 20):
                self.s.sendall(data)
        head = self.line()
        if not head.startswith("200"):
            raise ValueError(f"copy failed: {head}")
        return size

    def folder(self, name):
        self.ask(f'mkdir name="{inside(name)}"', ("410",))

    def get(self, name):
        self.ask(f'getfile name="{inside(name)}"')
        size, = struct.unpack("<I", self.r.read(4))
        return self.r.read(size)

    def memory(self, address, size):
        data = b""
        while len(data) < size:
            n = min(size - len(data), 4096)
            text = "".join(self.rows(f"getmem addr=0x{address + len(data):x} length=0x{n:x}"))
            if "?" in text:
                raise ValueError(f"unmapped memory near {address + len(data):#x}")
            data += bytes.fromhex(text)
        return data

    def shot(self):
        self.ask("screenshot")
        info = dict(re.findall(r"(\w+)=(0x[0-9a-fA-F]+|\d+)", self.line()))
        info = {k: int(v, 0) for k, v in info.items()}
        return info, self.r.read(info["framebuffersize"])


def inside(name):
    if not re.fullmatch(r"[\w .\\-]+", name) or ".." in name:
        raise ValueError(f"unsafe name {name!r}")
    return f"{HOME}\\{name}"


def png(path, info, data):
    w, h, pitch = info["width"], info["height"], info["pitch"]
    step = pitch // w
    if step != 4:
        raise ValueError(f"unexpected screen format {info}")
    rows = bytearray()
    for y in range(h):
        row = data[y * pitch:y * pitch + w * 4]
        rgb = bytearray(w * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = row[2::4], row[1::4], row[0::4]
        rows += b"\0" + rgb

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                           + chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b""))


def where(x):
    """Say what each thread is doing, naming functions from the last build."""
    root = Path(__file__).resolve().parent.parent / "build/port"
    names = dict(l.rstrip("\n").split(" ", 1) for l in open(root / "gen/names.txt"))
    table = []
    for l in open(root / "xbox/gh2.map", errors="replace"):
        m = re.match(r" *[0-9a-f]{4}:[0-9a-f]{8} +(\S+) +(?:0{8})?([0-9a-f]{8}) ", l)
        if m:
            n = m[1].lstrip("_")
            table.append((int(m[2], 16), names.get(n[2:], n) if n.startswith("f_") else n))
    table.sort()
    # cxbe may move the program; the first section tells by how much.
    def name(a):
        i = bisect.bisect_right(table, (a, "~")) - 1
        return f"{table[i][1]}+{a - table[i][0]:x}" if 0 <= i and a - table[i][0] < 0x8000 else ""
    for t in x.rows("threads"):
        stop = x.ask(f"isstopped thread={t}", ("408",))
        if stop.startswith("408"):
            continue
        rows = " ".join(x.rows(f"getcontext thread={t} control int full"))
        reg = {k.lower(): int(v, 16) for k, v in re.findall(r"(\w+)=0x([0-9a-fA-F]+)", rows)}
        print("thread", t, stop[5:], {k: f"{v:08x}" for k, v in reg.items()})
        print("  at", f"{reg['eip']:08x}", name(reg["eip"]))
        try:
            stack = x.memory(reg["esp"], 4096)
        except ValueError:
            continue
        seen = 0
        for i in range(0, len(stack), 4):
            n = name(struct.unpack_from("<I", stack, i)[0])
            if n and seen < 24:
                print("   ", n)
                seen += 1


def picture(x, path):
    """Copy the picture the running game last handed over out of its memory."""
    hold = symbol("gpu_hold")
    x.ask(f"setmem addr=0x{hold:x} data=01000000")
    for _ in range(100):
        if x.memory(hold, 4)[0] == 2:
            break
        time.sleep(.02)
    front, = struct.unpack("<I", x.memory(symbol("gpu_shown"), 4))
    data = x.memory(front | 0x80000000, 640 * 480 * 4)
    x.ask(f"setmem addr=0x{hold:x} data=00000000")
    png(path, {"width": 640, "height": 480, "pitch": 2560}, data)


def symbol(name):  # in the build last sent
    text = (Path(__file__).resolve().parent.parent / "build/port/xbox/sent.map").read_text(errors="replace")
    return int(re.search(rf"\s_{name} +([0-9a-f]+) ", text)[1], 16)


BUTTONS = {"green": 2, "red": 0x20, "yellow": 0x10, "blue": 0x40, "orange": 0x80, "up": 0x1000, "down": 0x4000,
           "start": 0x800, "select": 0x100, "cross": 0x40, "none": 0}


def steer(x, what):
    """Hold buttons for a moment, or give the game a line of its own script."""
    at = symbol("remote")

    def write(a, data):
        for i in range(0, len(data), 64):
            x.ask(f"setmem addr=0x{a + i:x} data={data[i:i + 64].hex()}")
    for w in what:
        if w == "two":  # plug a second guitar in
            write(at + 512, struct.pack("<I", 1))
            continue
        if w in ("mash", "still"):  # rubbish on every guitar until the song's screen goes
            write(at + 520, struct.pack("<I", w == "mash"))
            continue
        if w in ("stars", "nostars"):  # use star power as soon as it is earned, until the song's screen goes
            write(at + 528, struct.pack("<I", w == "stars"))
            continue
        if w in ("rehearse", "career", "hurry", "duet", "duet_wide", "duet_480i", "duet_wide_480i"):  # only a build with the robot player in it knows these (port/robot.h)
            write(at + 532, struct.pack("<I", {"rehearse": 1, "career": 2, "hurry": 3, "duet": 4, "duet_wide": 5, "duet_480i": 6, "duet_wide_480i": 7}[w]))
            continue
        to = at + 516 if w[0] == "2" else at  # 2green: the second player's
        w = w.lstrip("2")
        if w[0] == "{":
            write(at + 8, w.encode() + b"\0")
            write(at + 4, struct.pack("<I", 1))
            for _ in range(300):  # it waits for the game's first screen
                if not any(x.memory(at + 4, 4)):
                    break
                time.sleep(.1)
            else:
                write(at + 4, bytes(4))
                sys.exit(f"the game did not take {w}")
        else:
            write(to, struct.pack("<I", sum(BUTTONS[b] for b in w.split("+"))))
            time.sleep(.12)
            write(to, bytes(4))
        time.sleep(.25)


def main(args):
    verb = args[0] if args else "status"
    with Console() as x:
        if verb == "status":
            print([m for m in x.rows("modules") if " xbe" in m] or "no title module", x.ask("xbeinfo running", ("402",)))
        elif verb == "put":
            if x.ask(f'getfileattributes name="{HOME}"', ("402",)).startswith("402"):
                x.ask(f'mkdir name="{HOME}"')
            else:
                x.line(), x.line()
            if len(args) > 2 and "\\" in args[2]:
                x.folder(args[2].rsplit("\\", 1)[0])
            print("copied", x.put(args[1], args[2] if len(args) > 2 else Path(args[1]).name), "bytes")
        elif verb == "settle":  # before replacing a running game: let the chip finish
            if any('name=""' in m for m in x.rows("modules")):
                hold = symbol("gpu_hold")
                x.ask(f"setmem addr=0x{hold:x} data=01000000", ("404",))
                for _ in range(40):
                    if x.memory(hold, 4)[0] == 2:
                        break
                    time.sleep(.05)
                else:  # it has stopped: is the chip idle at least?
                    # Starting over a chip that stopped half way hangs the console.
                    x.ask("reboot")
                    print("restarting the console first")
                    for _ in range(40):
                        time.sleep(1.5)
                        try:
                            with Console(5) as y:
                                if any("XShell" in m for m in y.rows("modules")):
                                    break
                        except (OSError, EOFError, ValueError):
                            pass
                    else:
                        sys.exit("the console did not come back")
                    time.sleep(3)
        elif verb == "launch":
            try:
                print(x.ask(f'magicboot title="{inside(args[1] if len(args) > 1 else "default.xbe")}" debug'))
            except (ConnectionResetError, EOFError):  # it may start before it answers
                print("started")
        elif verb == "get":
            Path(args[2]).write_bytes(x.get(args[1]))
        elif verb == "ls":
            print("\n".join(x.rows(f'dirlist name="{HOME}{chr(92) + args[1] if len(args) > 1 else ""}"')))
        elif verb == "shot":
            info, data = x.shot()
            png(args[1], info, data)
            print(info)
        elif verb == "record":  # record <seconds>, into build/port/film
            at = symbol("recorder")
            x.ask(f"setmem addr=0x{at:x} data=01000000")
            time.sleep(float(args[1]))
            x.ask(f"setmem addr=0x{at:x} data=03000000")
            while x.memory(at, 4)[0]:
                time.sleep(.2)
        elif verb == "steer":
            steer(x, args[1:])
        elif verb == "picture":
            picture(x, args[1])
        elif verb == "where":
            where(x)
        elif verb == "reboot":
            print(x.ask("reboot"))
        else:
            raise SystemExit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
