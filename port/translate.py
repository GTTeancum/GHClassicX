"""Translate GH2's own program into native functions, one C function for each.

    port/translate.py <disc.iso> <output folder>

Registers become C locals. Only what the compiler's calling convention passes
(arguments, results, the stack pointer) crosses a call. Nothing here models a
processor: an unsupported instruction makes its function a named trap, so a
platform function that must be replaced cannot run by accident.
"""
import re
import struct
import sys
from bisect import bisect_right
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from inventory import open_volume  # noqa: E402
from mangled import takes  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
SYMBOLS = ROOT / "config/gh2-retail.symbols"
PROGRAM = "SLUS_214.47"
CODE = (".text", "obj_load", "rnd_load", "rnd_draw")
ARGS = tuple(range(4, 12))
FARGS = tuple(range(12, 20))
SAVED = {16, 17, 18, 19, 20, 21, 22, 23, 30}
FSAVED = set(range(20, 32))
SP, GP, RA = 29, 28, 31


class Unsupported(Exception):
    pass


def sx(v, bits=16):
    return v - (1 << bits) if v >> (bits - 1) & 1 else v


class Program:
    def __init__(self, data):
        self.data = data
        sh, = struct.unpack_from("<I", data, 32)
        size, count, names = struct.unpack_from("<3H", data, 46)
        rows = [struct.unpack_from("<10I", data, sh + i * size) for i in range(count)]
        table = rows[names][4]
        self.sections = {}
        for r in rows:
            at = table + r[0]
            self.sections[data[at:data.index(b"\0", at)].decode()] = r
        self.entry, = struct.unpack_from("<I", data, 24)
        self.words, self.ranges = {}, []
        for name in CODE:
            _, _, _, va, off, n = self.sections[name][:6]
            self.ranges.append((va, va + n))
            for i in range(n // 4):
                self.words[va + 4 * i] = struct.unpack_from("<I", data, off + 4 * i)[0]
        self.loaded = [(r[3], r[4], r[5]) for r in rows if r[1] == 1 and r[3]]

    def is_code(self, a):
        return a % 4 == 0 and a in self.words

    def read32(self, a):
        for va, off, n in self.loaded:
            if va <= a < va + n - 3:
                return struct.unpack_from("<I", self.data, off + a - va)[0]
        return None


class Function:
    def __init__(self, program, start, end, name):
        self.p, self.start, self.end, self.name = program, start, end, name
        self.tables = {}


ABSENT = 0x100000, 0x3d0000  # as in runtime.h and xbox.c: what lies between is not in the Xbox's memory


class Translator:
    def __init__(self, program, names, native=(), by_hand=()):
        self.p, self.by_hand = program, set(by_hand)
        self.names = dict(names)
        self.native = {n.lstrip("+") for n in native}
        self.kept = {n[1:] for n in native if n[0] == "+"}
        self.gp = self.find_gp()
        self.first, self.data = ABSENT
        self.early, self.asked = early(), set()
        self.leftovers = leftovers()
        self.problems = defaultdict(list)
        starts = set(a for a in self.names if program.is_code(a))
        for a, w in program.words.items():
            if w >> 26 == 3:
                t = (a & 0xf0000000) | (w & 0x3ffffff) << 2
                if program.is_code(t):
                    starts.add(t)
        for lo, _ in program.ranges:
            starts.add(lo)
        self.starts = sorted(starts)
        self.build()
        # Code addresses in data that are neither a start nor a switch label.
        labels = {t for f in self.functions.values() for ts in f.tables.values() for t in ts}
        extra = set()
        for name in (".data", ".rodata"):
            _, _, _, va, off, n = program.sections[name][:6]
            for i in range(0, n - 3, 4):
                t, = struct.unpack_from("<I", program.data, off + i)
                # Class tables pair each function with a small offset, so what stands
                # between two of those is a function whatever comes before it.
                around = struct.unpack_from("<5I", program.data, off + i - 8) if 8 <= i <= n - 12 else (1 << 31,) * 5
                paired = around[1] < 0x10000 and around[3] < 0x10000 and (around[0] in starts or around[4] in starts)
                if program.is_code(t) and t not in starts and t not in labels and (paired or self.opens(t)):
                    extra.add(t)
        extra |= {t for t in self.materialized() if t not in starts and t not in labels and self.opens(t)}
        self.extra = extra
        if extra:
            self.starts = sorted(starts | extra)
            self.build()

    def find_gp(self):
        """The small data pointer the linker recorded."""
        off = self.p.sections[".reginfo"][4]
        return struct.unpack_from("<I", self.p.data, off + 20)[0]

    def opens(self, a):
        """Does the code before a end, so that a can begin a function?"""
        # The compiler leaves dead "addiu sp" lines and padding between functions.
        for back in range(8, 64, 4):
            w = self.p.words.get(a - back)
            if w is None:
                return False
            if w == 0x03e00008 or w >> 26 == 2:
                return True
            if back > 8 and w and w >> 16 != 0x27bd:
                return False
            last = self.p.words.get(a - 4)
            if last and last >> 16 != 0x27bd and back > 8:
                return False
        return False

    def materialized(self):
        for a, w in self.p.words.items():
            if w >> 26 == 15:
                r, hi = w >> 16 & 31, (w & 0xffff) << 16
                for b in range(a + 4, a + 40, 4):
                    x = self.p.words.get(b)
                    if x is None:
                        break
                    if x >> 26 == 9 and x >> 21 & 31 == r:
                        t = hi + sx(x & 0xffff)
                        if self.p.is_code(t):
                            yield t
                        break

    def build(self):
        self.functions = {}
        for i, a in enumerate(self.starts):
            end = next(hi for lo, hi in self.p.ranges if lo <= a < hi)
            if i + 1 < len(self.starts):
                end = min(end, self.starts[i + 1])
            f = Function(self.p, a, end, self.names.get(a, f"func_{a:08x}"))
            self.functions[a] = f
            for pc in range(a, end, 4):
                w = self.p.words[pc]
                if w >> 26 == 0 and w & 63 == 8 and w >> 21 & 31 != RA:
                    targets = self.switch(f, pc, w >> 21 & 31)
                    if targets:
                        f.tables[pc] = targets

    def switch(self, f, pc, reg):
        """Resolve a compiler switch: lw reg, lo(index*4 + table); jr reg."""
        words = self.p.words
        at, off = None, 0
        for b in range(pc - 4, max(f.start, pc - 80) - 1, -4):
            w = words[b]
            if w >> 26 == 35 and w >> 16 & 31 == reg:
                at, off, base = b, sx(w & 0xffff), w >> 21 & 31
                break
        if at is None:
            return None
        inputs = {base}
        for b in range(at - 4, max(f.start, at - 80) - 1, -4):
            w = words[b]
            if w >> 26 == 0 and w & 63 in (33, 45) and w >> 11 & 31 in inputs:
                inputs |= {w >> 21 & 31, w >> 16 & 31}
            elif w >> 26 == 9 and w >> 16 & 31 in inputs and w >> 21 & 31 not in (SP, 0):
                off += sx(w & 0xffff)
                inputs.add(w >> 21 & 31)
            elif w >> 26 == 15 and w >> 16 & 31 in inputs:
                table = ((w & 0xffff) << 16) + off
                break
        else:
            return None
        bound = None
        for b in range(pc - 4, max(f.start, pc - 100) - 1, -4):
            w = words[b]
            if w >> 26 == 11:
                bound = w & 0xffff
                break
        out = []
        while bound is None or len(out) < bound:
            t = self.p.read32(table + 4 * len(out))
            if t is None or not f.start <= t < f.end or t % 4:
                break
            out.append(t)
        if not out or (bound is not None and len(out) != bound):
            self.problems["switch"].append(f"{f.name} at {pc:#x}: {len(out)} of {bound}")
            return out or None
        return out

    def write(self, folder, everything=False, chunks=96):
        """everything: a way in through R for every function, for the comparison in check.c."""
        if self.early.keys() - self.asked:
            raise SystemExit(f"port/early.txt: not at a plain step of a function: {[hex(a) for a in self.early.keys() - self.asked]}")
        folder = Path(folder)
        folder.mkdir(parents=True, exist_ok=True)
        bodies, protos, ways, names = [], [], [], []
        by_hand = "".join(f'void PASS n_{self.functions[a].name}(void) NAMED("n_{self.functions[a].name}");\n'
                          for a in self.starts if self.sigs[a].native)
        for a in self.starts:
            f, s = self.functions[a], self.sigs[a]
            body = f"// {f.name}\n"
            if s.native:
                body += s.hand_written(f"n_{f.name}")
                if f.name in self.kept:
                    o = s.kept
                    protos.append(o.proto(o.name) + ";")
                    body += (o.body.finish(o.name, o) if o.body else f"{o.proto(o.name)} {{ ps2_missing(0x{a:x}); }}\n") + o.shared(f"o_{f.name}")
                    names.append(f"void o_{f.name}(void);")
            elif s.body:
                body += s.body.finish(s.name, s)
            else:
                body += f"{s.proto(s.name)} {{ ps2_missing(0x{a:x}); }}\n"
            if everything or a in self.by_hand:
                body += s.shared(f"r_{a:08x}")
                ways.append(a)
            protos.append(f"{s.proto(s.name)} NAMED(\"f_{a:08x}\");")
            bodies.append(body)
        changed(folder / "calls.h", '#pragma once\n#include "ps2.h"\n' + "\n".join(protos) + "\n" + by_hand)
        changed(folder / "functions.h", "// The game's functions as code written by hand calls them: arguments and results in R.\n#pragma once\n"
                '#include "ps2.h"\n' + "".join(f"void f_{a:08x}(void) NAMED(\"r_{a:08x}\");\n" for a in ways) + "\n".join(names) + "\n" + by_hand)
        listed = ROOT / "port/hot.txt"  # those go in a file of their own, compiled for speed
        hot = set(listed.read_text().splitlines()) if listed.exists() else set()
        changed(folder / "hot.c", '#include "calls.h"\n' + "\n".join(b for a, b in zip(self.starts, bodies) if self.functions[a].name in hot))
        bodies = [b for a, b in zip(self.starts, bodies) if self.functions[a].name not in hot]
        total = sum(map(len, bodies))
        part, size, files = [], 0, 0
        for body in bodies:
            part.append(body)
            size += len(body)
            if size >= total / chunks:
                changed(folder / f"code_{files:03d}.c", '#include "calls.h"\n' + "\n".join(part))
                part, size, files = [], 0, files + 1
        if part:
            changed(folder / f"code_{files:03d}.c", '#include "calls.h"\n' + "\n".join(part))
            files += 1
        for old in folder.glob("code_*.c"):
            if int(old.stem[5:]) >= files:
                old.unlink()
        taken = [a for a in self.starts if self.sigs[a].taken]
        text = '#include "calls.h"\n// Every function that may be called through its address, in order.\nconst struct ps2_entry ps2_entries[] = {\n' + \
            "".join(f"{{0x{a:x}, (void*)f_{a:08x}}},\n" for a in taken) + \
            "};\nconst unsigned ps2_entry_count = sizeof ps2_entries / sizeof *ps2_entries;\n"
        if everything:
            text += "".join(f"void r_{a:08x}(void);\n" for a in ways) + "const struct ps2_known ps2_all[] = {\n" + \
                "".join(f"{{0x{a:x}, r_{a:08x}, {self.sigs[a].gives & RESULT != 0:d}, {self.sigs[a].gives & FRESULT != 0:d}}},\n" for a in ways) + "};\nconst unsigned ps2_all_count = sizeof ps2_all / sizeof *ps2_all;\n"
        changed(folder / "table.c", text)
        (folder / "names.txt").write_text("".join(f"{a:08x} {self.functions[a].name}\n" for a in self.starts))

    # ---- what every function takes and gives
    def taken(self, loose, slots):
        """Every function whose address is kept or worked out anywhere, and may so be called without naming it."""
        out = loose | set(slots)
        for f in self.functions.values():
            high, low = defaultdict(set), set()
            for pc in range(f.start, f.end, 4):
                w = self.p.words[pc]
                if w >> 26 == 15:
                    high[w >> 16 & 31].add((w & 0xffff) << 16)
                elif w >> 26 in (9, 13):
                    low.add((w >> 21 & 31, sx(w & 0xffff) if w >> 26 == 9 else w & 0xffff))
            out.update(a for r, l in low for h in high.get(r, ()) if (a := h + l) in self.functions and
                       self.functions[a].name not in NOT_TAKEN)
        return out

    def tables(self):
        """The slots each function stands in, in the classes' tables of functions: 8 bytes each, an offset for the
        object and the function, led by the one that names the type (or by nothing). Where a table may begin twice, both."""
        out, inside, words = defaultdict(set), set(), {}
        for name, row in self.p.sections.items():
            if row[1] == 1 and row[3] and name not in CODE:
                for i in range(0, row[5] - 3, 4):
                    words[row[3] + i], = struct.unpack_from("<I", self.p.data, row[4] + i)
        funcs = self.functions

        def entry(a):
            return words.get(a, 1 << 31) < 0x10000 and words.get(a + 4) in funcs and not frame(a + 4)

        def frame(a):  # where a function begins and how long it is, for the ways out of an exception
            return words[a] in funcs and words.get(a + 4) in (funcs[words[a]].end - words[a], funcs[words[a]].end - words[a] - 4)
        for a in sorted(words):
            if not entry(a) or entry(a - 8):
                continue
            starts = [a - 8]
            while entry(a):
                name = funcs[words[a + 4]].name
                if name.startswith("__tf"):
                    starts = [a]
                elif name.startswith("func_") and words[a] == 0 or len(starts) == 1 and starts[0] == a - 8:
                    starts.append(a)
                out[words[a + 4]].update(a + 4 - b for b in starts)
                inside.add(a + 4)
                a += 8
        loose = {v for a, v in words.items() if v in funcs and a not in inside and not frame(a)}
        return out, loose

    def origin(self, nodes, back, i, r):
        """The one step that set register r as step i finds it, or None."""
        found, seen, pending = set(), set(), list(back[i])
        while pending:
            i = pending.pop()
            if i in seen:
                continue
            seen.add(i)
            if any(x == r for x, _ in nodes[i].defs):
                found.add(i)
            elif i == 0 or (nodes[i].kind in ("call", "any") and LOST >> r & 1):
                return None
            else:
                pending.extend(back[i])
        return found.pop() if len(found) == 1 else None

    def slot_of(self, b, i):
        """The slot a call goes through: the function read at slot + 4 of the table that slot holds the offset of."""
        nodes, words = b.nodes, self.p.words
        back = b.back
        test = max(k for k in range(i) if nodes[k].kind == "test" and nodes[k].pc == nodes[i].pc)
        at = self.origin(nodes, back, test, words[nodes[i].pc] >> 21 & 31)
        if at is None or words[nodes[at].pc] >> 26 != 35:
            return 0
        w = words[nodes[at].pc]
        base, slot = w >> 21 & 31, sx(w & 0xffff)
        table = self.origin(nodes, back, at, base)
        if table is None:
            return 0
        w = words[nodes[table].pc]
        choices = [(base, slot, table)]
        if w >> 26 == 9 and w >> 21 & 31 not in (SP, 0, GP):
            choices.append((w >> 21 & 31, slot + sx(w & 0xffff), self.origin(nodes, back, table, w >> 21 & 31)))
        for base, slot, table in choices:
            if table is not None and slot % 8 == 4 and slot > 0 and words[nodes[table].pc] >> 26 == 35:
                for k, n in enumerate(nodes):
                    w = words.get(n.pc, 0)
                    if n.seen and n.kind in ("plain", "slot") and w >> 26 == 33 and sx(w & 0xffff) == slot - 4 and \
                            self.origin(nodes, back, k, w >> 21 & 31) == table:
                        return "slot", slot
        return 0

    def settle(self, hand=None):
        """Works out, over the whole program, what each function takes and gives, and how much of it."""
        hand = hand or {}
        self.sigs, self.traps = {}, []
        sigs = self.sigs
        slots, loose = self.tables()
        taken = self.taken(loose, slots)
        groups = {0: Sig("any", (None,))}
        for a in taken:
            for x in slots.get(a, ()):
                groups.setdefault(("slot", x), Sig(f"slot {x}", (None,)))
        for g in groups.values():
            g.groups, g.taken = (), True
        for a in self.starts:
            f = self.functions[a]
            mine = [groups["slot", x] for x in slots.get(a, ())] + ([groups[0]] if a in taken else [])
            s = sigs[a] = Sig(f"f_{a:08x}", tuple(mine))
            s.f = f
            if f.name in TAKES_NOTHING or f.name.startswith("_GLOBAL_$"):
                s.most = 0
            elif (said := takes(f.name)) is not None:
                ints, floats = said
                # Moved up by one when it gives back an object.
                s.most = sum(1 << r for r in range(4, min(12, 5 + len(ints)))) | sum(1 << 32 + r for r in range(12, min(20, 12 + floats)))
                s.short = sum(1 << 4 + i for i in range(min(8, len(ints))) if ints[i] == "i" and (i == 0 or ints[i - 1] == "i"))
                s.long = sum(1 << 4 + i for i in range(min(8, len(ints))) if ints[i] == "l")
            if mine:  # none of these takes 64 bits: checked below
                s.short = ARGUMENTS
            for g in mine:
                g.members = g.members or []
                g.members.append(a)
            if f.name in self.native:
                s.native = True
                s.needs, s.seen_in, s.wide_out = hand.get(f.name, (sum(1 << r for r in range(4, 12)) | sum(1 << 32 + r for r in range(12, 16)), 0, True))
                if f.name in self.kept:
                    o = sigs["o", a] = Sig(f"k_{f.name}".replace("$", "D"))
                    o.f, o.gives, o.seen_out = f, RESULT | FRESULT, True
                    s.kept, o.most, o.short = o, s.most, s.short
        for key, s in sigs.items():
            if s.native:
                continue
            try:
                b = s.body = Emitter(self, s.f)
                b.go()
                b.follow()
            except Unsupported as e:
                s.body = None
                self.traps.append((s.f.start, s.f.name, str(e)))
                continue
            if b.anywhere_too:
                b.back = [[] for _ in b.nodes]
                for i, n in enumerate(b.nodes):
                    if n.seen:
                        for x in n.next:
                            b.back[x].append(i)
                for i, n in enumerate(b.nodes):
                    if n.seen and n.kind in ("any", "anytail"):
                        n.target = self.slot_of(b, i)
                        if n.target:
                            sigs_group = groups.setdefault(n.target, Sig(f"slot {n.target[1]}", ()))
                            sigs_group.taken = True
                b.calls = {n.target for n in b.nodes if n.seen and n.kind in ("call", "tail", "any", "anytail")}
        self.groups = groups
        sigs.update(groups)
        for a in self.by_hand & set(sigs):
            sigs[a].gives |= RESULT | FRESULT
            sigs[a].seen_out = True
        callers = defaultdict(set)
        for key, s in sigs.items():
            if s.body:
                for c in s.body.calls:
                    callers[c].add(key)
        keys = {id(s): k for k, s in sigs.items()}
        order = {k: i for i, k in enumerate(sigs)}
        pending, rounds = set(sigs), 0
        while pending:
            work, pending = sorted(pending, key=order.get, reverse=True), set()
            rounds += 1
            for key in work:
                s = sigs[key]
                before = s.needs
                if s.body:
                    found = {}
                    s.needs |= s.body.look(sigs, s.gives, found) & self.can_take(s)
                    for c, want in found.items():
                        self.want(sigs, c, want, pending)
                elif s.native and s.f.name in self.kept:
                    s.needs |= sigs["o", key].needs
                s.needs &= s.most
                if s.needs != before or rounds == 1:
                    pending |= callers[key]
                    if key.__class__ is tuple and key[0] == "o":
                        pending.add(key[1])
                    for g in s.groups:
                        if s.needs & ~g.needs:
                            g.needs |= s.needs
                            pending |= callers[keys[id(g)]]
        for s in sigs.values():
            if s.body:
                s.body.name_webs(sigs, s)
        for s in sigs.values():
            if s.taken and s.body and (odd := s.body.own_wide() & s.needs):
                raise SystemExit(f"{s.f.name} takes 64 bits and is called through an address: {list(bits(odd))}")
        # A result no way out of the function ever sets is none.
        self.trim(sigs)
        pending = set(sigs)
        while pending:
            work, pending = pending, set()
            for key in work:
                s = sigs[key]
                if s.body:
                    b = s.body
                    wide, seen, used = b.widths(sigs, s)
                    for t, r, w in b.arguments_to:
                        if w in wide:
                            self.widen(sigs, t, 1 << r, pending)
                    for t in {t for t, w in b.results_of if w in (seen if t.__class__ is int and t and not sigs[t].taken else used)} | (set(b.passed_on) if s.seen_out else set()):
                        self.look_whole(sigs, t, pending)
                    # At a call to an address nobody can say whether a leftover there was meant. Then only what is
                    # handled as 64 bits counts as 64 bits, not what is merely compared, unless a call by name says so.
                    s.seen_in |= sum(1 << r for r, w in b.params.items() if r < 32 and
                                     (w in used or (w in seen and (not s.taken or (s.long | s.wide_by_name) >> r & 1))))
                    s.wide_out = s.wide_out or any(w in wide for w in b.returned) or any(sigs[t].wide_out for t in b.passed_on)
                elif s.native and s.f.name in self.kept:
                    o = sigs["o", key]
                    self.widen(sigs, ("o", key), s.wide_in, pending)
                    s.seen_in |= o.seen_in
                    s.wide_out = s.wide_out or o.wide_out
                now = s.seen_in & s.needs, s.wide_out, s.wide_in
                if getattr(s, "told", None) != now:
                    s.told = now
                    s.seen_in &= s.needs
                    pending |= callers[key]
                    if key.__class__ is tuple and key[0] == "o":
                        pending.add(key[1])
                    for g in s.groups:
                        # None of the functions called through an address gives back 64 bits: the only wide results among
                        # them are leftovers in ones that give nothing (Copy, UpdateSphere, Poll and the like).
                        if s.seen_in & s.wide_in & ~g.seen_in:
                            g.seen_in |= s.seen_in & s.wide_in
                            pending |= callers[keys[id(g)]]
        return rounds

    def want(self, sigs, key, want, pending):
        s = sigs[key]
        if want & ~s.gives:
            s.gives |= want
            pending.add(key)
            for m in s.members:
                self.want(sigs, m, want, pending)

    def widen(self, sigs, key, mask, pending, by_name=True):
        """Someone passes a whole 64 bits there. Whoever may be called in one's place must expect the same."""
        s = sigs[key]
        mask &= s.needs
        if by_name and s.taken and not s.members and mask & ~s.short & ~s.wide_by_name:
            s.wide_by_name |= mask & ~s.short
            pending.add(key)
        mask &= ~s.wide_in & ~s.short
        if mask:
            s.wide_in |= mask
            pending.add(key)
            for m in s.members:
                self.widen(sigs, m, mask, pending, False)
            for g in s.groups:
                g.wide_in |= mask

    def look_whole(self, sigs, key, pending):
        s = sigs[key]
        if not s.seen_out:
            s.seen_out = True
            pending.add(key)
            for m in s.members:
                self.look_whole(sigs, m, pending)

    def can_take(self, s):
        """Arguments; and a piece split off another function shares its registers."""
        return s.most if s.taken or s.f.name not in SPLIT_OFF else ARGUMENTS | KEPT

    def trim(self, sigs):
        again = True
        for s in sigs.values():
            s.can = s.body.defined if s.body else RESULT | FRESULT if s.native or not hasattr(s, 'f') else 0
        while again:
            again = False
            for s in sigs.values():
                if s.body:
                    for t in s.body.passed_on:
                        more = (sigs[t].can if t.__class__ is int and t else RESULT | FRESULT) & ~s.can
                        if more:
                            s.can |= more
                            again = True
        for s in sigs.values():
            s.gives &= s.can


def changed(path, text):
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def branch_target(pc, w):
    op = w >> 26
    if op in (4, 5, 6, 7, 20, 21, 22, 23) or (op == 1 and w >> 16 & 31 in (0, 1, 2, 3)) or \
            (op == 17 and w >> 21 & 31 == 8):
        return pc + 4 + (sx(w & 0xffff) << 2)
    if op == 2:
        return (pc & 0xf0000000) | (w & 0x3ffffff) << 2
    return None


def is_branch(w):
    op = w >> 26
    return (op in (2, 3, 4, 5, 6, 7, 20, 21, 22, 23) or (op == 1 and w >> 16 & 31 in (0, 1, 2, 3, 16, 17)) or
            (op == 17 and w >> 21 & 31 == 8) or (op == 0 and w & 63 in (8, 9)))


def ends(words, f):
    """Control cannot run past the last instruction."""
    a = f.end - 4
    while a > f.start and words[a] == 0:
        a -= 4
    for b in (a - 4, a):
        if b >= f.start:
            w = words[b]
            if w >> 26 == 2 or (w >> 26 == 0 and w & 63 == 8) or (w >> 26 == 4 and w >> 16 & 0x3ff == 0):
                return True
    # An unreachable tail follows calls that never return.
    return False


RESULT, RESULT2, FRESULT = 1 << 2, 1 << 3, 1 << 32
ARGUMENTS = sum(1 << r for r in ARGS) | sum(1 << 32 + r for r in FARGS)
KEPT = sum(1 << r for r in SAVED) | sum(1 << 32 + r for r in FSAVED)
TAKES_NOTHING = {"__pure_virtual", "__terminate", "__get_eh_context", "__get_eh_info", "__do_global_ctors", "__main", "eh_context_initialize",
                 "__get_dynamic_handler_chain", "__sjthrow", "__sjpopnthrow", "__default_terminate"}
NOT_TAKEN = {"SetVolume__28_GLOBAL_$N$Options.cppSmbaaafPM9BeatMatchFP9BeatMatchf_v"}  # its address is only like a number in sn_log
SPLIT_OFF = {"sn_floor", "_b2d"}
# What a call leaves without a meaning: everything the original compiler did not keep across one.
LOST = sum(1 << r for r in (1, *range(2, 16), 24, 25, 31)) | sum(1 << 32 + r for r in range(20)) | \
    sum(1 << 64 + r for r in (1, *range(2, 16), 24, 25))
# How much of a value a use looks at: all 64 bits, the low 32, what its result needs, or all only because the PS2
# compares nothing less.
WHOLE, LOW, PART, TEST = 2, 0, 1, 3


class Node:
    """One step of a function: an instruction, or a part of a branch (its test, its delay slot, where it goes)."""
    __slots__ = ("pc", "kind", "uses", "defs", "use", "define", "pure", "to", "next", "target", "live", "web_in",
                 "web_out", "seen", "sp", "low", "dead")

    def __init__(self, pc, kind):
        self.pc, self.kind = pc, kind  # kind: plain, test, call, tail, any (an address), anytail, return
        self.uses, self.defs = [], []  # (register, how much), (register, rule)
        self.next, self.to = [], []
        self.pure, self.target, self.seen, self.sp, self.low, self.dead = False, None, False, None, False, False
        self.web_in, self.web_out, self.live = {}, {}, 0


def bits(mask):
    while mask:
        low = mask & -mask
        yield low.bit_length() - 1
        mask ^= low


PURE_SPECIAL = {0, 2, 3, 4, 6, 7, 10, 11, 16, 18, 20, 22, 23, *range(32, 48), 56, 58, 59, 60, 62, 63}


def pure(w):
    """Only gives a value: nothing is lost by leaving it out when nobody wants that value."""
    op, rs, fn = w >> 26, w >> 21 & 31, w & 63
    if op == 0:
        return fn in PURE_SPECIAL
    if op == 17:
        return rs in (0, 4) or rs == 20 or (rs == 16 and fn in (0, 1, 2, 3, 4, 5, 6, 7, 28, 29, 36))
    return op in (8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 26, 27, 30, 32, 33, 34, 35, 36, 37, 38, 39, 49, 55)


class Emitter:
    """Goes through one function twice in the same order: once to note what each step uses and gives, and, when the
    whole program has been worked out from that, once to write it."""

    def __init__(self, t, f):
        self.t, self.f = t, f
        self.nodes, self.writing, self.at, self.n = [], False, 0, None
        self.flags, self.vf = set(), set()
        self.forced, self.skip = set(), set()
        self.falls = True
        self.first = {}  # address: the step that begins there
        self.webs, self.quads = {}, {}
        self.fixed, self.before, self.after = stack_moves(t.p.words, f)
        self.frame = self.tells = self.runs_on = False
        self.long_product = any(t.p.words[a] >> 26 == 0 and t.p.words[a] & 63 in (17, 19) for a in range(f.start, f.end, 4))

    # ---- steps
    def step(self, pc, kind):
        if self.writing:
            self.n = self.nodes[self.at]
            assert self.n.pc == pc and self.n.kind == kind
        else:
            self.n = Node(pc, kind)
            self.n.low = self.before.get(pc, 0)
            self.nodes.append(self.n)
        self.at += 1
        return self.at - 1

    def link(self, a, *b):
        if not self.writing:
            self.nodes[a].to.extend(b)

    # ---- registers
    def use(self, r, much):
        if not self.writing:
            self.n.uses.append((r, much))
            return "0"
        web = self.n.web_in.get(r)
        return "0" if web is None else self.webs[web]

    def give(self, r, value, rule):
        """rule: 32 a sign-extended 32-bit result, 64 anything, 0 as narrow as what it is made of."""
        if not self.writing:
            self.n.defs.append((r, rule))
            return ";"
        web = self.n.web_out.get(r)
        return ";" if web is None else f"{self.webs[web]} = {value};"

    def g(self, r, much=WHOLE):
        if r == 0:
            return "0LL"
        if r == GP:
            return f"((s64)0x{self.t.gp:x})"
        if r == SP and self.fixed:
            self.n.sp = "value"
            return f"((s64)(s32)(sp + {self.n.low}))"
        return self.use(r, much)

    def w32(self, r):
        return "0" if r == 0 else f"(s32){self.g(r, LOW)}"

    def h(self, r):
        return "0ULL" if r in (0, GP) else self.use(64 + r, WHOLE)

    def set(self, r, value, rule=32):
        if r == 0:
            return ";"
        if r == SP:
            return self.move_stack(value)
        return self.give(r, value, rule)

    def move_stack(self, value):
        if self.fixed:
            if not self.writing or not self.frame:
                return ";"
            return f"R.sp = sp + {self.after.get(self.n.pc, 0)};" if self.tells else ";"
        text = self.give(SP, value, 32)
        return f"{text} R.sp = (u32){self.webs[self.n.web_out[SP]]};" if self.writing and SP in self.n.web_out else text

    def fp(self, r):
        return self.use(32 + r, WHOLE)

    def sethi(self, r, value):
        return self.give(64 + r, value, 64) if r else ";"

    def whole(self, webs, r):
        """The variable that carries register r's 16 bytes in one piece, when they are only carried."""
        return self.quads.get(webs.get(r)) if self.writing else None

    def setf(self, r, value):
        return self.give(32 + r, value, 32)

    def v(self, r):
        self.vf.add(r)
        return f"v{r}"

    def address(self, w):
        base, off = w >> 21 & 31, sx(w & 0xffff)
        if base == 0:
            return f"0x{off & 0xffffffff:x}u"
        if base == GP:
            return f"0x{(self.t.gp + off) & 0xffffffff:x}u"
        if base == SP and self.fixed:
            self.n.sp = self.n.sp or "slot"
            return f"sp + {self.n.low + off}"
        return f"(u32){self.g(base, LOW)} + {off}" if off else f"(u32){self.g(base, LOW)}"

    def in_program(self, base, off):
        """What a load from a fixed place among the program's own instructions finds: they are not in memory."""
        at = self.known.get(self.n.web_in.get(base)) if self.writing else None
        if at is None or not self.t.first <= at + off < self.t.data:
            return None
        if self.t.p.words[self.n.pc] >> 26 != 35:
            raise Unsupported("a part of a word of the program")
        return self.t.p.words[at + off]

    # ---- everything else
    def plain(self, pc, w):
        if w == 0 or pc in self.skip:
            return ";"
        op, rs, rt, rd, sa, fn = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w >> 6 & 31, w & 63
        imm = sx(w & 0xffff)
        g = self.g
        if op == 0:
            return self.special(fn, rs, rt, rd, sa)
        if op == 1 and rt == 24:
            return ";"  # mtsab, used only with qfsrv
        if op in (8, 9):
            if rs == 0:
                return self.set(rt, f"{imm}")
            if rs == GP:
                return self.set(rt, f"(s32)0x{(self.t.gp + imm) & 0xffffffff:x}")
            if rs == SP and self.fixed and rt == SP:
                return self.move_stack(None)
            return self.set(rt, f"(s32)((u32){g(rs, LOW)} + {imm})")
        if op == 10:
            return self.set(rt, f"{g(rs, TEST)} < {imm}")
        if op == 11:
            return self.set(rt, f"(u64){g(rs, TEST)} < (u64){imm}LL")
        if op == 12:
            return self.set(rt, f"{g(rs, LOW)} & 0x{w & 0xffff:x}")
        if op == 13:
            return self.set(rt, f"{g(rs, PART)} | 0x{w & 0xffff:x}", 0)
        if op == 14:
            return self.set(rt, f"{g(rs, PART)} ^ 0x{w & 0xffff:x}", 0)
        if op == 15:
            return self.set(rt, f"(s32)0x{(w & 0xffff) << 16:x}")
        if op in (24, 25):
            if rs == 0:
                return self.set(rt, f"{imm}")
            if rs == SP and self.fixed and rt == SP:
                return self.move_stack(None)
            return self.set(rt, f"(s64)((u64){g(rs, PART)} + {imm}LL)", 64)
        if op in (26, 27, 34, 38, 44, 45, 42, 46):
            return self.unaligned(pc, w, op, rt)
        at = self.address(w) if op in (30, 31, 49, 54, 57, 62) or 32 <= op < 44 or op in (55, 63) else ""
        load = {32: "S8", 33: "S16", 35: "S32", 36: "U8", 37: "U16", 39: "U32", 55: "S64"}
        if op in load:
            fixed = self.in_program(rs, off=sx(w & 0xffff))
            return self.set(rt, f"{load[op]}({at})" if fixed is None else f"(s32)0x{fixed:x}", 64 if op in (39, 55) else 32)
        store = {40: ("U8", "u8"), 41: ("U16", "u16"), 43: ("U32", "u32"), 63: ("S64", "s64")}
        if op in store:
            m, c = store[op]
            return f"{m}({at}) = ({c}){g(rt, WHOLE if op == 63 else LOW)};"
        if op == 30:
            if rt == 0:
                return ";"
            whole = self.whole(self.n.web_out, rt)
            lo, hi = self.set(rt, "S64(a)", 64), self.sethi(rt, "S64(a + 8)")
            if whole:
                return f"{whole} = VEC(({at}) & ~15u);"
            return f"{{ u32 a = ({at}) & ~15u; {lo} {hi} }}"
        if op == 31:
            whole = self.whole(self.n.web_in, rt)
            lo, hi = g(rt), self.h(rt)
            if whole or rt == 0:
                return f"VEC(({at}) & ~15u) = {whole or '(vec){0, 0, 0, 0}'};"
            return f"{{ u32 a = ({at}) & ~15u; S64(a) = {lo}; S64(a + 8) = {hi}; }}"
        if op == 49:
            return self.setf(rt, f"F32({at})")
        if op == 57:
            return f"F32({at}) = {self.fp(rt)};"
        if op == 54:
            return f"{self.v(rt)} = VEC(({at}) & ~15u);" if rt else ";"
        if op == 62:
            return f"VEC(({at}) & ~15u) = {self.v(rt)};"
        if op in (47, 51):
            return ";"  # cache and prefetch hints
        if op == 16 and rs == 0 and rd == 9:
            return self.set(rt, "(s32)ps2_count()")
        if op == 17:
            return self.cop1(w, rs, rt, rd, sa, fn)
        if op == 18:
            return self.cop2(w, rs, rt, rd, sa, fn)
        if op == 28:
            return self.mmi(rs, rt, rd, sa, fn)
        raise Unsupported(f"instruction {w:08x} at {pc:#x}")

    def unaligned(self, pc, w, op, rt):
        """The compiler's unaligned pairs become a single access."""
        words, f = self.t.p.words, self.f
        base, off = w >> 21 & 31, sx(w & 0xffff)
        mate, span, left = {26: (27, 7, 1), 27: (26, 7, 0), 34: (38, 3, 1), 38: (34, 3, 0),
                            44: (45, 7, 1), 45: (44, 7, 0), 42: (46, 3, 1), 46: (42, 3, 0)}[op]
        want = off - span if left else off + span
        for step in (4, -4):
            for b in range(pc + step, pc + 9 * step, step):
                x = words.get(b)
                if x is None or not f.start <= b < f.end or is_branch(x) or max(b, pc) in self.labels:
                    break
                if x >> 26 == mate and x >> 16 & 31 == rt and x >> 21 & 31 == base and sx(x & 0xffff) == want:
                    if any(is_branch(words[k]) or k in self.labels for k in range(min(b, pc) + 4, max(b, pc) + 1, 4)):
                        break
                    low = off if not left else want
                    at = self.address(base << 21 | low & 0xffff)
                    load = op in (26, 27, 34, 38)
                    if load:
                        # Both halves are read by the later one, unless the base is overwritten.
                        lead = step == 4
                        if rt == base:
                            if lead:
                                self.early[b] = True
                                return self.set(rt, f"{'S64' if span == 7 else 'S32'}({at})", 64 if span == 7 else 32)
                            return ";"
                        return ";" if lead else self.set(rt, f"{'S64' if span == 7 else 'S32'}({at})", 64 if span == 7 else 32)
                    if step == 4:
                        return ";"
                    return f"{'S64' if span == 7 else 'U32'}({at}) = {'(s64)' if span == 7 else '(u32)'}{self.g(rt)};"
                d = defines(x)
                if base in d or rt in d:
                    break
        at = self.address(w)
        name = {26: "ldl", 27: "ldr", 34: "lwl", 38: "lwr", 44: "sdl", 45: "sdr", 42: "swl", 46: "swr"}[op]
        if op in (26, 27, 34, 38):
            return self.set(rt, f"ps2_{name}({at}, {self.g(rt)})", 64 if name != "lwl" else 32)
        return f"ps2_{name}({at}, {self.g(rt)});"

    def special(self, fn, rs, rt, rd, sa):
        g, s = self.g, self.set
        if fn in (0, 2, 3):
            x = g(rt, LOW)
            return s(rd, {0: f"(s32)((u32){x} << {sa})", 2: f"(s32)((u32){x} >> {sa})", 3: f"(s32){x} >> {sa}"}[fn])
        if fn in (4, 6, 7):
            n, x = f"((u32){g(rs, LOW)} & 31)", g(rt, LOW)
            return s(rd, {4: f"(s32)((u32){x} << {n})", 6: f"(s32)((u32){x} >> {n})", 7: f"(s32){x} >> {n}"}[fn])
        if fn in (10, 11):
            if not rd:
                return ";"
            return s(rd, f"{g(rt, TEST)} {'==' if fn == 10 else '!='} 0 ? {g(rs, PART)} : {g(rd, PART)}", 0)
        if fn == 12:
            raise Unsupported("system call")
        if fn == 13:
            return "ps2_break();"
        if fn == 52:
            return f"if ({g(rs, TEST)} == {g(rt, TEST)}) ps2_break();"
        if fn == 15:
            return ";"
        if fn in (16, 18):
            self.flags.add("hl")
            return s(rd, "hi" if fn == 16 else "lo", 64 if self.long_product else 32)
        if fn in (17, 19):
            self.flags.add("hl")
            return f"{'hi' if fn == 17 else 'lo'} = {g(rs)};"
        if fn in (20, 22, 23):
            n, x = f"((u32){g(rs, LOW)} & 63)", g(rt, PART if fn == 20 else WHOLE)
            return s(rd, {20: f"(s64)((u64){x} << {n})", 22: f"(s64)((u64){x} >> {n})", 23: f"(s64){x} >> {n}"}[fn], 64)
        if fn in (24, 25):
            self.flags.add("hl")
            c = "(s64)(s32)" if fn == 24 else "(u64)(u32)"
            return f"{{ s64 p = (s64)({c}{g(rs, LOW)} * {c}{g(rt, LOW)}); lo = (s32)p; hi = (s32)(p >> 32); }} {s(rd, 'lo')}"
        if fn in (26, 27):
            self.flags.add("hl")
            return f"ps2_div{'u' if fn == 27 else ''}({self.w32(rs)}, {self.w32(rt)}, &lo, &hi);"
        if fn in (32, 33, 34, 35):
            return s(rd, f"(s32)((u32){g(rs, LOW)} {'+' if fn < 34 else '-'} (u32){g(rt, LOW)})")
        if fn in (36, 37, 38):
            return s(rd, f"{g(rs, PART)} {'&|^'[fn - 36]} {g(rt, PART)}", 0)
        if fn == 39:
            return s(rd, f"~({g(rs, PART)} | {g(rt, PART)})", 0)
        if fn == 42:
            return s(rd, f"{g(rs, TEST)} < {g(rt, TEST)}")
        if fn == 43:
            return s(rd, f"(u64){g(rs, TEST)} < (u64){g(rt, TEST)}")
        if fn in (44, 45, 46, 47):
            if fn < 46 and rt == 0:
                return s(rd, g(rs, PART), 0)
            if fn < 46 and rs == 0:
                return s(rd, g(rt, PART), 0)
            return s(rd, f"(s64)((u64){g(rs, PART)} {'+' if fn < 46 else '-'} (u64){g(rt, PART)})", 64)
        if fn in (56, 58, 59, 60, 62, 63):
            n = sa + (32 if fn >= 60 else 0)
            x = g(rt, WHOLE if fn & 3 else PART)
            return s(rd, {0: f"(s64)((u64){x} << {n})", 2: f"(s64)((u64){x} >> {n})", 3: f"(s64){x} >> {n}"}[fn & 3],
                     64 if fn & 3 == 0 or n < 32 or (n == 32 and fn & 3 == 2) else 32)
        raise Unsupported(f"special {fn}")

    def cop1(self, w, fmt, ft, fs, fd, fn):
        fp = self.fp
        if fmt == 0:
            return self.set(ft, f"(s32)ps2_bits({fp(fs)})")
        if fmt == 4:
            return self.setf(fs, f"ps2_float((u32){self.g(ft, LOW)})")
        if fmt == 20 and fn == 32:
            return self.setf(fd, f"(float)(s32)ps2_bits({fp(fs)})")
        if fmt == 16:
            two = {0: "+", 1: "-", 2: "*"}
            if fn in two:
                return self.setf(fd, f"{fp(fs)} {two[fn]} {fp(ft)}")
            if fn == 3:
                return self.setf(fd, f"ps2_fdiv({fp(fs)}, {fp(ft)})")
            if fn == 4:
                return self.setf(fd, f"ps2_sqrt({fp(ft)})")
            if fn == 5:
                return self.setf(fd, f"ps2_abs({fp(fs)})")
            if fn == 6:
                return self.setf(fd, fp(fs))
            if fn == 7:
                return self.setf(fd, f"-{fp(fs)}")
            if fn == 36:
                return self.setf(fd, f"ps2_float(ps2_trunc({fp(fs)}))")
            if fn in (50, 52, 54):
                self.flags.add("fc")
                return f"fc = {({50: 'ps2_eq', 52: 'ps2_lt', 54: 'ps2_le'})[fn]}({fp(fs)}, {fp(ft)});"
            if fn in (24, 26, 28, 29, 30, 31):
                self.flags.add("acc")
                a, b = fp(fs), fp(ft)
                return {24: f"acc = {a} + {b};", 26: f"acc = {a} * {b};", 28: self.setf(fd, f"acc + {a} * {b}"),
                        29: self.setf(fd, f"acc - {a} * {b}"), 30: f"acc += {a} * {b};", 31: f"acc -= {a} * {b};"}[fn]
        raise Unsupported(f"float operation {fmt}.{fn}")

    def cop2(self, w, rs, rt, rd, sa, fn):
        v = self.v
        if rs == 1:
            if rt == 0:
                return ";"
            return (f"{{ s64 x; u64 y; ps2_from_vec({v(rd)}, &x, &y); {self.set(rt, 'x', 64)} "
                    f"{self.sethi(rt, 'y')} }}")
        if rs == 5:
            return f"{v(rd)} = ps2_to_vec({self.g(rt)}, {self.h(rt)});" if rd else ";"
        if rs == 2 and rd == 22:
            self.flags.add("q")
            return self.set(rt, "(s32)ps2_bits(q)")
        if rs == 6 and rd == 22:
            self.flags.add("q")
            return f"q = ps2_float((u32){self.g(rt, LOW)});"
        if rs == 6 and rd == 21:
            self.flags.add("vi")
            return f"vi = ps2_float((u32){self.g(rt, LOW)});"
        if rs < 16:
            raise Unsupported(f"vector control register {rs}.{rd}")
        mask = rs & 15
        m = f"0x{mask:x}"
        ft, fs, fd = rt, rd, sa

        def put(r, value):
            if r == 0:
                return ";"
            return f"{v(r)} = {value};" if mask == 15 else f"{v(r)} = ps2_blend({v(r)}, {value}, {m});"

        def acc(value):
            self.flags.add("va")
            return f"va = {value};" if mask == 15 else f"va = ps2_blend(va, {value}, {m});"

        def arithmetic(kind, b, dest):
            a = v(fs)
            if kind == "MADD":
                self.flags.add("va")
                return dest(f"(va + {a} * {b})")
            if kind == "MSUB":
                self.flags.add("va")
                return dest(f"(va - {a} * {b})")
            if kind in ("MAX", "MINI"):
                return dest(f"ps2_v{kind.lower()}({a}, {b})")
            return dest(f"({a} {({'ADD': '+', 'SUB': '-', 'MUL': '*'})[kind]} {b})")

        def scalar(which):
            self.flags.add(which)
            return f"ps2_splat({which})"

        if fn < 60:
            dest = lambda x: put(fd, x)  # noqa: E731
            if fn < 28:
                kind = ("ADD", "SUB", "MADD", "MSUB", "MAX", "MINI", "MUL")[fn >> 2]
                return arithmetic(kind, f"SPLAT({v(ft)}, {fn & 3})", dest)
            simple = {28: ("MUL", "q"), 29: ("MAX", "vi"), 30: ("MUL", "vi"), 31: ("MINI", "vi"), 32: ("ADD", "q"),
                      33: ("MADD", "q"), 34: ("ADD", "vi"), 35: ("MADD", "vi"), 36: ("SUB", "q"), 37: ("MSUB", "q"),
                      38: ("SUB", "vi"), 39: ("MSUB", "vi")}
            if fn in simple:
                kind, which = simple[fn]
                return arithmetic(kind, scalar(which), dest)
            whole = {40: "ADD", 41: "MADD", 42: "MUL", 43: "MAX", 44: "SUB", 45: "MSUB", 47: "MINI"}
            if fn in whole:
                return arithmetic(whole[fn], v(ft), dest)
            if fn == 46:
                self.flags.add("va")
                return f"{v(fd)} = ps2_blend({v(fd)}, va - ps2_cross({v(fs)}, {v(ft)}), 0xe);" if fd else ";"
            raise Unsupported(f"vector operation {fn}")
        k = sa << 2 | fn & 3
        dest = acc
        if k < 16 or 24 <= k < 28:
            kind = "MUL" if k >= 24 else ("ADD", "SUB", "MADD", "MSUB")[k >> 2]
            return arithmetic(kind, f"SPLAT({v(ft)}, {k & 3})", dest)
        if 16 <= k < 20:
            return put(ft, f"ps2_itof({v(fs)}, {(0, 4, 12, 15)[k - 16]})")
        if 20 <= k < 24:
            return put(ft, f"ps2_ftoi({v(fs)}, {(0, 4, 12, 15)[k - 20]})")
        whole = {40: "ADD", 41: "MADD", 42: "MUL", 44: "SUB", 45: "MSUB"}
        if k in whole:
            return arithmetic(whole[k], v(ft), dest)
        if k == 29:
            return put(ft, f"ps2_vabs({v(fs)})")
        if k == 46:
            self.flags.add("va")
            return f"va = ps2_blend(va, ps2_cross({v(fs)}, {v(ft)}), 0xe);"
        if k in (47, 59):
            return ";"
        if k == 48:
            return put(ft, v(fs))
        if k == 49:
            return put(ft, f"ps2_rotate({v(fs)})")
        fsf, ftf = mask & 3, mask >> 2
        if k in (56, 57, 58):
            self.flags.add("q")
            a, b = f"{v(fs)}[{fsf}]", f"{v(ft)}[{ftf}]"
            return "q = " + {56: f"ps2_fdiv({a}, {b});", 57: f"ps2_sqrt({b});",
                             58: f"ps2_fdiv({a}, ps2_sqrt({b}));"}[k]
        raise Unsupported(f"vector operation 2.{k}")

    def mmi(self, rs, rt, rd, sa, fn):
        g, h = self.g, self.h

        def both(lo, hi):
            if rd == 0:
                return ";"
            text = f"{{ s64 x = {lo}; u64 y = {hi}; "
            return text + f"{self.set(rd, 'x', 64)} {self.sethi(rd, 'y')} }}"
        if fn == 0:
            self.flags.add("hl")
            return (f"{{ s64 p = (s64)((u64)(u32)lo | (u64)hi << 32) + (s64)(s32){g(rs, LOW)} * (s32){g(rt, LOW)}; "
                    f"lo = (s32)p; hi = (s32)(p >> 32); }} {self.set(rd, 'lo')}")
        if fn in (24, 25):
            self.flags.add("hl1")
            c = "(s64)(s32)" if fn == 24 else "(u64)(u32)"
            return (f"{{ s64 p = (s64)({c}{g(rs, LOW)} * {c}{g(rt, LOW)}); lo1 = (s32)p; hi1 = (s32)(p >> 32); }} "
                    f"{self.set(rd, 'lo1')}")
        if fn in (16, 18):
            self.flags.add("hl1")
            return self.set(rd, "hi1" if fn == 16 else "lo1")
        k = fn, sa
        if k == (9, 14):
            return both(g(rt), f"(u64){g(rs)}")
        if k == (41, 14):
            return both(f"(s64){h(rs)}", h(rt))
        if k == (8, 18):
            return both(f"(s64)((u64)(u32){g(rt)} | (u64){g(rs)} << 32)",
                        f"(u64){g(rt)} >> 32 | ((u64){g(rs)} >> 32 << 32)")
        if k == (40, 18):
            return both(f"(s64)((u64)(u32){h(rt)} | {h(rs)} << 32)", f"{h(rt)} >> 32 | ({h(rs)} >> 32 << 32)")
        logic = {(9, 18): "&", (9, 19): "^", (41, 18): "|"}
        if k in logic:
            o = logic[k]
            return both(f"{g(rs)} {o} {g(rt)}", f"{h(rs)} {o} {h(rt)}")
        if k == (41, 19):
            return both(f"~({g(rs)} | {g(rt)})", f"~({h(rs)} | {h(rt)})")
        raise Unsupported(f"multimedia operation {fn}.{sa}")

    # ---- one function, in order
    def go(self, writing=False):
        words, f, out = self.t.p.words, self.f, []
        self.writing, self.at, self.falls = writing, 0, True
        if not writing:
            self.labels = {t for pc in range(f.start, f.end, 4) if (t := branch_target(pc, words[pc])) is not None and f.start <= t < f.end}
            for ts in f.tables.values():
                self.labels.update(ts)
            self.spared()
        pc = f.start
        while pc < f.end:
            if pc in self.labels:
                out.append(f"L{pc:x}:;")
            w, first, was = words[pc], self.at, len(out)
            if is_branch(w):
                out.extend(self.branch(pc, w))
                if writing and not self.nodes[first].seen:  # nothing leads here
                    del out[was:]
                self.first[pc] = first
                if pc + 4 in self.labels and pc + 4 < f.end:
                    if self.falls:
                        out.append(f"goto L{pc + 8:x};")
                        self.forced.add(pc + 8)
                    out.append(f"L{pc + 4:x}:;")
                    self.first[pc + 4] = self.at
                    self.simple(pc + 4, words[pc + 4], out)
                pc += 8
                if pc in self.forced and pc not in self.labels and pc < f.end:
                    out.append(f"L{pc:x}:;")
                continue
            self.first[pc] = first
            self.simple(pc, w, out)
            pc += 4
        if not writing:
            self.runs_on = any(f.end in n.to for n in self.nodes)
        if self.runs_on:
            self.first[f.end] = self.at
            out.append(f"L{f.end:x}:;")
            if f.end in self.t.functions:
                out.extend(self.tail(f.end, f.end))
            else:
                self.step(f.end, "return")
                out.append("ps2_trap(0x%x);" % f.end)
        return out

    def simple(self, pc, w, out):
        i = self.step(pc, "plain")
        self.n.pure = pure(w) and pc not in self.skip
        early = self.ask(pc)
        text = self.plain(pc, w)
        if not self.writing or self.n.seen:
            out.append(early if self.writing and self.n.dead else early + text)
        self.link(i, pc + 4)

    def ask(self, pc):
        """What port/early.txt wants asked for here."""
        text = ""
        self.t.asked.add(pc)
        for r, way, places in self.t.early.get(pc, ()):
            at = f"(u32){self.g(r, LOW)}"
            for off, follow in way:
                at = f"U32({at} + {off})" if follow else f"{at} + {off}"
            text += f"{{ const u32 a = {at}; " + " ".join(f"EARLY(a + {n});" for n in places) + " }\n"
        return text

    def branch(self, pc, w):
        op, rs, rt = w >> 26, w >> 21 & 31, w >> 16 & 31
        words, f = self.t.p.words, self.f
        self.falls = True
        slot = words.get(pc + 4)
        if slot is None or is_branch(slot):
            raise Unsupported("branch in a delay slot")
        test = self.step(pc, "test")
        if op == 0:
            t = self.w32(rs) if rs != RA or w & 63 == 9 else ""
        elif op not in (2, 3, 17) and not (op in (4, 20) and rs == rt):
            a, b = self.g(rs, TEST), self.g(rt, TEST) if op != 1 else ""
        at = self.step(pc + 4, "slot")
        self.n.pure = pure(slot) and pc + 4 not in self.skip
        delay = self.plain(pc + 4, slot)
        if self.writing and self.n.dead:
            delay = ";"
        self.link(test, at)
        if op == 0:
            if w & 63 == 9:
                return [f"{{ u32 t = {t}; {delay}"] + self.anywhere(pc, at, False) + ["}"]
            self.falls = False
            if rs == RA:
                self.link(at, self.step(pc, "return"))
                return [delay, self.leave()]
            if pc in f.tables:
                self.link(at, *f.tables[pc])
                body = " ".join(f"case 0x{x:x}: goto L{x:x};" for x in dict.fromkeys(f.tables[pc]))
                return [f"{{ u32 t = {t}; {delay} switch (t) {{ {body} default: ps2_trap(0x{pc:x}); }} }}"]
            return [f"{{ u32 t = {t}; {delay}"] + self.anywhere(pc, at, True) + ["}"]
        t = branch_target(pc, w)
        if op == 3:
            t = (pc & 0xf0000000) | (w & 0x3ffffff) << 2
            self.link(at, self.step(pc, "call"))
            self.link(self.at - 1, pc + 8)
            return [delay, self.call(t)]
        inside = f.start <= t < f.end
        if op == 2 or (op in (4, 20) and rs == rt):
            self.falls = False
            self.link(at, t if inside else self.at)
            return [delay] + ([f"goto L{t:x};"] if inside else self.tail(pc, t))
        likely = op in (20, 21, 22, 23)
        if op == 1:
            if rt in (16, 17):
                raise Unsupported("branch and link")
            cond, likely = f"{a} {'>=' if rt & 1 else '<'} 0", rt in (2, 3)
        elif op == 17:
            kind = w >> 16 & 3
            self.flags.add("fc")
            cond, likely = "fc" if kind & 1 else "!fc", kind >= 2
        else:
            cond = {0: f"{a} == {b}", 1: f"{a} != {b}", 2: f"{a} <= 0", 3: f"{a} > 0"}[op & 3]
        self.link(test if likely else at, pc + 8)
        self.link(at, t if inside else self.at)
        jump = [f"goto L{t:x};"] if inside else self.tail(pc, t)
        if likely:
            return [f"if ({cond}) {{ {delay}"] + jump + ["}"]
        return [f"{{ int c = {cond}; {delay} if (c) {{"] + jump + ["} }"]

    # ---- calls. What each function takes and gives is settled by Translator.settle.
    def tail(self, pc, target):
        self.step(pc, "tail")
        if target not in self.t.functions:
            raise Unsupported(f"jump to {target:#x}")
        self.n.target = target
        if not self.writing:
            return []
        return [self.pass_on(self.t.sigs[target], self.t.sigs[target].text(target))]

    def call(self, target):
        if target not in self.t.functions:
            raise Unsupported(f"call to {target:#x}")
        self.n.target = target
        if not self.writing:
            return ""
        s = self.t.sigs[target]
        return self.take(s, s.text(target))

    def anywhere(self, pc, slot, last):
        self.link(slot, self.step(pc, "anytail" if last else "any"))
        if not last:
            self.link(self.at - 1, pc + 8)
        if not self.writing:
            self.n.target = 0
            return []
        s = self.t.sigs[self.n.target]
        text = "((ps2_code*)ps2_find(t))"
        return [self.pass_on(s, text) if last else self.take(s, text)]

    def value(self, r):
        web = self.n.web_in.get(r)
        return None if web is None or self.webs[web] == "0" else self.webs[web]

    def arguments(self, s):
        """What is written out before the call, and what goes in the brackets."""
        lead, given = "", []
        if s.taken:
            for r in CLASS_ARGS:
                v = self.value(r) if s.needs >> r & 1 else None
                if v and s.wide >> r & 1:
                    lead += f"R.r[{r}] = {v}; "
                given.append(f"(s32){v}" if v else "UNSET")
            for r in CLASS_FARGS:
                given.append((self.value(r) if s.needs >> r & 1 else None) or "UNSET_F")
            for r in bits(s.needs & ~CLASS_MASK):
                if v := self.value(r):
                    lead += f"R.f[{r - 32}] = {v}; " if r >= 32 else f"R.r[{r}] = {v}; "
        else:
            for r in bits(s.needs):
                v = self.value(r)
                given.append((v or "UNSET_F") if r >= 32 else (v or "UNSET") if s.wide >> r & 1 else f"(s32){v}" if v else "UNSET")
        return lead, ", ".join(given)

    def take(self, s, text):
        n = self.n
        lead, given = self.arguments(s)
        # A result the function never sets is left as it was.
        r2, r3, f0 = (self.webs[n.web_out[r]] if r in n.web_out and s.gives >> r & 1 else None for r in (2, 3, 32))
        result = f"{r2} = " if r2 else f"{f0} = " if f0 and not s.taken and not s.gives & RESULT else ""
        text = f"{lead}{result}{text}({given});"
        if f0 and not result.startswith(f0):
            text += f" {f0} = R.f[0];"
        if r3:
            text += f" {r3} = R.r[3];"
        return text

    def pass_on(self, s, text):
        lead, given = self.arguments(s)
        text = f"{text}({given})"
        there = "" if s.gives & RESULT or not s.gives & FRESULT or s.taken else "R.f[0] = "  # its other result comes back by itself
        if self.gives & RESULT:
            return f"{lead}return {text};" if s.gives & RESULT else f"{lead}{there}{text}; return 0;"
        if self.gives & FRESULT:
            if self.me.taken:
                return f"{lead}{there}{text}; return;"
            return f"{lead}return {text};" if there else f"{lead}{text}; return R.f[0];"
        return f"{lead}{text}; return;"

    def leave(self):
        if not self.writing:
            return ""
        text = "" if self.fixed else "R.sp = entry_sp; "
        if self.gives & RESULT2:
            text += f"R.r[3] = {self.value(3) or 0}; "
        if self.gives & FRESULT and (self.me.taken or self.gives & RESULT):
            text += f"R.f[0] = {self.value(32) or 0}; "
        if self.gives & RESULT:
            return f"{{ {text}return {self.value(2) or 0}; }}"
        return f"{{ {text}return {self.value(32) or 0}; }}" if self.gives & FRESULT and not self.me.taken else f"{{ {text}return; }}"

    # ---- once all is settled: which step's value each use sees
    def follow(self):
        """Links the steps, leaving out what cannot be reached, in stretches that run from top to bottom."""
        nodes, first = self.nodes, self.first
        for n in nodes:
            n.next = [t if t < 0x100000 else first[t] for t in dict.fromkeys(n.to)]
        ways = Counter()
        pending = [0]
        nodes[0].seen = True
        ways[0] = 1
        while pending:
            for t in nodes[pending.pop()].next:
                ways[t] += 1
                if not nodes[t].seen:
                    nodes[t].seen = True
                    pending.append(t)
        self.runs, start = [], {}
        for i, n in enumerate(nodes):
            if not n.seen or (ways[i] == 1 and i and nodes[i - 1].seen and i in nodes[i - 1].next and len(nodes[i - 1].next) == 1):
                continue
            run = [i]
            while len(nodes[run[-1]].next) == 1 and nodes[run[-1]].next[0] == run[-1] + 1 and ways[run[-1] + 1] == 1:
                run.append(run[-1] + 1)
            start[i] = len(self.runs)
            self.runs.append(run)
        # A step reached only from one that is not just above it begins a stretch of its own.
        held = {i for run in self.runs for i in run}
        for i, n in enumerate(nodes):
            if n.seen and i not in held:
                run = [i]
                while len(nodes[run[-1]].next) == 1 and nodes[run[-1]].next[0] == run[-1] + 1 and run[-1] + 1 not in held and ways[run[-1] + 1] == 1:
                    run.append(run[-1] + 1)
                held.update(run)
                start[i] = len(self.runs)
                self.runs.append(run)
        self.leads = [[start[t] for t in nodes[run[-1]].next] for run in self.runs]
        self.steps = []
        for run in self.runs:
            rows = []
            for i in run:
                n, uses, defs = nodes[i], 0, 0
                for r, _ in n.uses:
                    uses |= 1 << r
                for r, _ in n.defs:
                    defs |= 1 << r
                if uses or defs or n.kind in ("call", "tail", "any", "anytail", "return"):
                    rows.append((n, n.kind, uses, defs, n.pure))
            rows.reverse()
            self.steps.append(rows)
        self.into = [0] * len(self.runs)
        self.calls = {n.target for n in nodes if n.seen and n.kind in ("call", "tail")}
        self.anywhere_too = any(n.seen and n.kind in ("any", "anytail") for n in nodes)

    def look(self, sigs, gives, found):
        """What is wanted at each point, last to first. found: what this function wants of the ones it calls."""
        into, leads, steps = self.into, self.leads, self.steps
        order = range(len(steps) - 1, -1, -1)
        again = True
        while again:
            again = False
            for b in order:
                live = 0
                for t in leads[b]:
                    live |= into[t]
                for n, kind, uses, defs, light in steps[b]:
                    if kind == "plain" or kind == "slot" or kind == "test":
                        if light and not live & defs:
                            n.dead = True
                            continue
                        n.dead = False
                        n.live = live & defs
                        live = live & ~defs | uses
                    elif kind == "return":
                        live = gives
                    else:
                        target = n.target
                        if kind[-4:] == "tail":
                            found[target] = found.get(target, 0) | gives
                            live = 0
                        else:
                            n.live = live & (RESULT | RESULT2 | FRESULT)
                            found[target] = found.get(target, 0) | n.live
                        live = live & ~LOST | sigs[target].needs
                        if not self.fixed:
                            live |= 1 << SP
                if live & ~into[b]:
                    into[b] |= live
                    again = True
        return into[0]

    def name_webs(self, sigs, me):
        """Every value that lives through this function gets a variable of its own."""
        self.gives, self.me = me.gives, me
        parent, reg = [], []

        def new(r):
            parent.append(len(parent))
            reg.append(r)
            return len(parent) - 1

        def find(w):
            while parent[w] != w:
                parent[w] = parent[parent[w]]
                w = parent[w]
            return w
        joined = [{r: new(r) for r in bits(m)} for m in self.into]
        self.params = {r: w for r, w in joined[0].items() if me.needs >> r & 1 or (r == SP and not self.fixed)}
        real = set(self.params.values())
        for b, run in enumerate(self.runs):
            now = dict(joined[b])
            for i in run:
                n = self.nodes[i]
                if n.dead:
                    continue
                kind = n.kind
                uses = [r for r, _ in n.uses]
                if kind == "return":
                    uses = bits(me.gives)
                elif kind not in ("plain", "slot", "test"):
                    uses = [*bits(sigs[n.target].needs), *(() if self.fixed else (SP,))]
                n.web_in = {r: now[r] for r in uses if r in now}
                if kind in ("call", "any"):
                    for r in LOST_LIST:
                        now.pop(r, None)
                    gone = bits(n.live)
                else:
                    gone = [r for r, _ in n.defs]
                for r in gone:
                    if n.live >> r & 1:
                        now[r] = n.web_out[r] = new(r)
                        real.add(now[r])
                    else:
                        now.pop(r, None)
            for t in self.leads[b]:
                for r, w in joined[t].items():
                    if r in now:
                        a, c = find(now[r]), find(w)
                        if a != c:
                            parent[a] = c
        for n in self.nodes:
            n.web_in = {r: find(w) for r, w in n.web_in.items()}
            n.web_out = {r: find(w) for r, w in n.web_out.items()}
        self.params = {r: find(w) for r, w in self.params.items()}
        self.reg, self.real = reg, {find(w) for w in real}
        # What decides how wide each one is.
        self.wide_from, self.made_of, self.looked_at, self.compared, self.part_of, broken = set(), [], set(), set(), [], set()
        words = self.t.p.words
        for n in self.nodes:
            if not n.seen or n.dead or n.kind not in ("plain", "slot", "test"):
                continue
            op = words[n.pc] >> 26
            to = [w for r, w in n.web_out.items() if r < 32]
            for r, much in n.uses:
                w = n.web_in.get(r)
                if w is None or r >= 32:
                    continue
                if much == WHOLE:
                    self.looked_at.add(w)
                elif much == TEST:
                    self.compared.add(w)
                elif much == PART:
                    self.part_of += [(w, x) for x in to]
                if op != 31 or n.kind == "test":
                    broken.add(w)
            for r, rule in n.defs:
                w = n.web_out.get(r)
                if w is None or r >= 32:
                    continue
                if rule == 64:
                    self.wide_from.add(w)
                elif rule == 0:
                    self.made_of += [(w, n.web_in[x]) for x, much in n.uses if much == PART and x in n.web_in]
                if op != 30:
                    broken.add(w)
        self.arguments_to, self.results_of, self.returned, self.odd = [], [], set(), set()
        for n in self.nodes:
            if not n.seen or n.kind in ("plain", "slot", "test"):
                continue
            broken.update(n.web_in.values())
            broken.update(n.web_out.values())
            if n.kind == "return":
                if 2 in n.web_in:
                    self.returned.add(n.web_in[2])
                if 3 in n.web_in:
                    self.looked_at.add(n.web_in[3])
                continue
            self.arguments_to += [(n.target, r, w) for r, w in n.web_in.items() if r < 32 and r != SP]
            if 2 in n.web_out:
                self.results_of.append((n.target, n.web_out[2]))
            if 3 in n.web_out:
                self.wide_from.add(n.web_out[3])
        broken.update(self.params.values())
        self.passed_on = [n.target for n in self.nodes if n.seen and n.kind in ("tail", "anytail")]
        self.whole_ones = {w for w in self.real if reg[w] < 32 and w not in broken}
        self.defined = 0
        for n in self.nodes:
            if n.seen and n.kind == "return":
                self.defined |= sum(1 << r for r, w in n.web_in.items() if w in self.real)

    def own_wide(self):
        """Arguments this function itself handles as 64 bits."""
        back, out = {w: r for r, w in self.params.items() if r < 32}, 0
        for n in self.nodes:
            if n.seen and not n.dead and n.kind in ("plain", "slot"):
                w = self.t.p.words[n.pc]
                op, fn = w >> 26, w & 63
                same = op in (12, 13, 14) or (op == 0 and (fn in (10, 11, 36, 37, 38, 39) or (fn in (44, 45) and 0 in (w >> 21 & 31, w >> 16 & 31))))
                for r, much in n.uses:
                    if n.web_in.get(r) in back and (much == WHOLE or (much == PART and not same)):
                        out |= 1 << back[n.web_in[r]]
        return out

    def widths(self, sigs, me):
        """Narrow values stay so until shown otherwise; and those nobody looks at whole need not be whole."""
        wide = set(self.wide_from)
        wide.update(w for r, w in self.params.items() if me.wide_in >> r & 1)
        wide.update(w for t, w in self.results_of if sigs[t].wide_out)
        again = True
        while again:
            again = False
            for a, b in self.made_of:
                if b in wide and a not in wide:
                    wide.add(a)
                    again = True
        def spread(seen):
            again = True
            while again:
                again = False
                for a, b in self.part_of:
                    if b in seen and a not in seen:
                        seen.add(a)
                        again = True
            return seen
        used = set(self.looked_at)
        used.update(w for t, r, w in self.arguments_to if sigs[t].seen_in >> r & 1)
        if me.seen_out:
            used |= self.returned
        used = spread(used)
        seen = spread(used | self.compared)
        self.wide = wide & seen
        return wide, seen, used

    def finish(self, name, me):
        """The function in C."""
        self.gives = me.gives
        used = set()
        for n in self.nodes:
            if n.seen and not n.dead:
                used.update(n.web_in.values())
                used.update(n.web_out.values())
        count, self.webs, self.quads, decl = Counter(), defaultdict(lambda: "0"), {}, []
        given = defaultdict(list)  # where each value comes from
        for n in self.nodes:
            for w in n.web_out.values():
                given[w].append(self.t.p.words.get(n.pc, 0))
        self.known = {w: (x[0] & 0xffff) << 16 for w, x in given.items() if len(x) == 1 and x[0] >> 26 == 15 and w not in self.params.values()}
        starts = {w: r for r, w in self.params.items()}
        for w in sorted(used & self.real, key=lambda w: (self.reg[w], w)):
            r = self.reg[w]
            letter = "q" if w in self.whole_ones else "r" if r < 32 else "f" if r < 64 else "h"
            count[letter, r] += 1
            text = self.webs[w] = f"{letter}{r & 31}" + (f"_{count[letter, r]}" if count[letter, r] > 1 else "")
            if letter == "q":
                self.quads[w] = text
            kind = {"q": "vec", "f": "float", "h": "u64", "r": "s64" if w in self.wide else "s32"}[letter]
            start = me.start(starts[w]) if w in starts else "{0}" if letter == "q" else "0"
            decl.append(f"{kind} {text} = {start};" if start != text else "")
        live = [n for n in self.nodes if n.seen and not n.dead]
        calls = [n for n in live if n.kind in ("call", "tail", "any", "anytail")]
        left = {n.kind for n in live if n.kind in ("tail", "anytail", "return") and self.after.get(n.pc + 4, n.low)}  # not where it was
        self.frame = any(n.sp for n in live) or bool(left)
        self.tells = bool(calls) or "return" in left
        if self.fixed and self.frame:
            decl.append("u32 sp = R.sp;")
        if not self.fixed:
            decl.append("u32 entry_sp = R.sp;")
        body = "\n".join(line for line in self.go(True) if line and line != ";")
        for r in sorted(self.vf):
            decl.append(f"vec v{r} = {{0, 0, 0, {1 if r == 0 else 0}}};")
        for flag, text in (("hl", "s64 lo = 0, hi = 0;"), ("hl1", "s64 lo1 = 0, hi1 = 0;"), ("fc", "int fc = 0;"), ("acc", "float acc = 0;"),
                           ("va", "vec va = {0, 0, 0, 0};"), ("q", "float q = 0;"), ("vi", "float vi = 0;")):
            if flag in self.flags:
                decl.append(text)
        body = "".join(f"U32(R.sp + {at}) = {value}u;\n" for at, value in self.t.leftovers.get(self.f.start, ())) + body
        return f"{me.proto(name)} {{\n{' '.join(decl)}\n{body}\n}}\n"

    def spared(self):
        """Saves of a caller's registers: stores while they still hold them."""
        words, f = self.t.p.words, self.f
        pending, seen = [(f.start, frozenset())], {}
        while pending:
            pc, done = pending.pop()
            while f.start <= pc < f.end:
                known = seen.get(pc)
                merged = done if known is None else known | done
                if known is not None and merged == known:
                    break
                seen[pc] = done = merged
                w = words[pc]
                if is_branch(w):
                    slot = words.get(pc + 4, 0) if pc + 4 < f.end else 0
                    seen[pc + 4] = seen.get(pc + 4, frozenset()) | done
                    done = done | defines(slot) | defines(w)
                    t = branch_target(pc, w)
                    if t is not None and f.start <= t < f.end:
                        pending.append((t, done))
                    if pc in f.tables:
                        pending.extend((x, done) for x in f.tables[pc])
                    if w >> 26 == 2 or (w >> 26 == 0 and w & 63 == 8) or (w >> 26 == 4 and w >> 16 & 0x3ff == 0):
                        break
                    pc += 8
                    continue
                done = done | defines(w)
                pc += 4
        for pc, done in seen.items():
            w = words[pc]
            op, rt = w >> 26, w >> 16 & 31
            if w >> 21 & 31 == SP and ((op in (31, 63, 43) and (rt in SAVED or rt == RA) and rt not in done) or
                                       (op == 57 and rt in FSAVED and rt + 32 not in done)):
                self.skip.add(pc)


def stack_moves(words, f):
    """Where the stack pointer stands before and after each step, when that is always the same place."""
    before, after, done, pending = {}, {}, set(), [(f.start, 0)]

    def move(w):
        return sx(w & 0xffff) if w >> 26 in (9, 25) and w >> 21 & 31 == SP and w >> 16 & 31 == SP else 0

    def at_step(pc, w, at):
        if before.setdefault(pc, at) != at or (SP in defines(w) and not (w >> 26 in (9, 25) and w >> 21 & 31 == SP)):
            return False
        after[pc] = at + move(w)
        return True
    while pending:
        pc, at = pending.pop()
        while f.start <= pc < f.end:
            w = words[pc]
            if not at_step(pc, w, at):
                return False, {}, {}
            if pc in done:
                break
            done.add(pc)
            if not is_branch(w):
                at += move(w)
                pc += 4
                continue
            slot = words.get(pc + 4, 0) if pc + 4 < f.end else 0
            if pc + 4 < f.end and not at_step(pc + 4, slot, at):
                return False, {}, {}
            ahead = at + move(slot)
            likely = w >> 26 in (20, 21, 22, 23) or (w >> 26 == 1 and w >> 16 & 2) or (w >> 26 == 17 and w >> 17 & 1)
            t = branch_target(pc, w)
            for x in (*(() if t is None else (t,)), *f.tables.get(pc, ())):
                if f.start <= x < f.end:
                    pending.append((x, ahead))
            if w >> 26 == 2 or (w >> 26 == 0 and w & 63 == 8) or (w >> 26 in (4, 20) and w >> 16 & 0x3ff == 0):
                break
            at, pc = at if likely else ahead, pc + 8
    return True, before, after


CLASS_ARGS, CLASS_FARGS = (4, 5, 6), (12, 13, 14, 15)
CLASS_MASK = sum(1 << r for r in CLASS_ARGS) | sum(1 << 32 + r for r in CLASS_FARGS)
CLASS_FARGS = tuple(32 + r for r in CLASS_FARGS)
LOST_LIST = tuple(bits(LOST))


class Sig:
    """What one function takes and gives. Those whose address is taken all go by one pattern, as nobody knows at such
    a call which it will be: three whole numbers and four others in registers, the rest left in R."""

    def __init__(self, name, groups=()):
        self.name, self.groups, self.members = name, groups, ()
        self.needs = self.gives = self.wide_in = self.seen_in = 0
        self.wide_out = self.seen_out = False
        self.taken = bool(groups)
        self.body, self.native = None, False
        # Its name says what it can take at most, and which of that is no more than 32 bits. Leftovers in the other
        # registers are not arguments, though a call further on may look as if it wanted them.
        self.most, self.short, self.long, self.wide_by_name = ARGUMENTS, 0, 0, 0

    @property
    def wide(self):
        return self.wide_in & self.seen_in

    @property
    def wide_result(self):
        return (self.wide_out and self.seen_out) or any(g.wide_out and g.seen_out for g in self.groups)

    def text(self, target):
        return self.name

    def result(self):
        return ("s64" if self.wide_result else "s32") if self.gives & RESULT else "float" if self.gives & FRESULT and not self.taken else "void"

    def proto(self, name):
        if self.taken:
            args = [f"s32 a{r}" for r in CLASS_ARGS] + [f"float a{r}" for r in CLASS_FARGS]
        else:
            args = [f"float a{r}" if r >= 32 else f"{'s64' if self.wide >> r & 1 else 's32'} a{r}" for r in bits(self.needs)]
        return f"{self.result()} PASS {name}({', '.join(args) or 'void'})"

    def start(self, r):
        if r == SP:
            return "(s32)R.sp"
        if self.taken and (not CLASS_MASK >> r & 1 or (r < 32 and self.wide >> r & 1)):
            return f"R.f[{r - 32}]" if r >= 32 else f"R.r[{r}]"
        return f"a{r}"

    def from_shared(self):
        """The call, with everything taken from R."""
        def get(r):
            if not self.needs >> r & 1:
                return "UNSET_F" if r >= 32 else "UNSET"
            return f"R.f[{r - 32}]" if r >= 32 else f"R.r[{r}]"
        return ", ".join(map(get, (*CLASS_ARGS, *CLASS_FARGS) if self.taken else bits(self.needs)))

    def shared(self, name):
        """A way in for code written by hand, which leaves the arguments in R and looks for the result there."""
        to = "R.r[2] = " if self.gives & RESULT else "R.f[0] = " if self.gives & FRESULT and not self.taken else ""
        return f"void {name}(void) {{ {to}{self.name}({self.from_shared()}); }}\n"

    def hand_written(self, n_name):
        """The way in to a function written by hand."""
        text = "".join(f" R.f[{r - 32}] = a{r};" if r >= 32 else f" R.r[{r}] = a{r};" if not self.taken or not self.wide >> r & 1 else ""
                       for r in bits(self.needs & (CLASS_MASK if self.taken else ~0)))
        if self.taken:
            text += "".join(f" R.r[{r}] = (s32)R.r[{r}];" for r in bits(self.needs & ~CLASS_MASK & 0xfff) if not self.wide >> r & 1)
        end = "return R.r[2];" if self.gives & RESULT else "return R.f[0];" if self.gives & FRESULT and not self.taken else ""
        return f"{self.proto(self.name)} {{{text} {n_name}(); {end} }}\n"


def reads(w):
    """General registers, and float registers offset by 32, an instruction takes."""
    op, rs, rt, fn = w >> 26, w >> 21 & 31, w >> 16 & 31, w & 63
    if w == 0:
        return ()
    if op == 0:
        return (rt,) if fn in (0, 2, 3, 56, 58, 59, 60, 62, 63) else (rs,) if fn in (8, 9, 17, 19) else (rs, rt)
    if op in (4, 5, 20, 21, 31, 40, 41, 42, 43, 44, 45, 46, 63, 28):
        return rs, rt
    if op == 57:
        return rs, rt + 32
    if op in (2, 3, 15):
        return ()
    if op == 17:
        if rs == 4:
            return (rt,)
        if rs in (16, 20):
            return (w >> 11 & 31) + 32, *(() if fn in (4, 5, 6, 7, 32, 36) else (rt + 32,))
        return ((w >> 11 & 31) + 32,) if rs == 0 else ()
    if op == 18:
        return (rt,) if rs in (5, 6) else ()
    return (rs,)


def defines(w):
    op, rs, rt, rd, fn = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w & 63
    if op == 0:
        return frozenset() if fn in (8, 12, 13, 15, 17, 19, 26, 27, 52) else frozenset((rd,))
    if op in (8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 26, 27, 30, 32, 33, 34, 35, 36, 37, 38, 39, 55):
        return frozenset((rt,))
    if op == 49:
        return frozenset((rt + 32,))
    if op == 17:
        if rs == 0:
            return frozenset((rt,))
        if rs == 4:
            return frozenset((rd + 32,))
        if rs in (16, 20) and fn < 48:
            return frozenset(((w >> 6 & 31) + 32,))
    if op == 18 and rs in (1, 2):
        return frozenset((rt,))
    if op == 28:
        return frozenset((rd,))
    if op == 3:
        return frozenset((RA,))
    return frozenset()


def load(image):
    v = open_volume(image)
    _, size, start = next(f for f in v.files if f[0] == PROGRAM)
    data = v.read(start, 0, size)
    names = {}
    for line in SYMBOLS.read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#"):
            a, name = line.split(" ", 1)
            names[int(a, 16)] = name.strip()
    return Program(data), names


BY_HAND = ("ahead.c", "strings.c", "kernel.c", "graphics.c", "gpu.c", "remote.c", "saves.c", "games.c", "careers.c", "movies.c", "data.h", "record.c", "xbox.c")
WHOLE_ARGUMENTS = {"__muldi3": (4, 5), "sceLseek64": (5,), "SetRegister__5PsRndiUlUl": (6, 7)}  # others hold 32 bits


def leftovers():
    """port/leftover.txt: {function: [(where from the stack it starts with, what lies there)]}"""
    out = {}
    for line in (ROOT / "port/leftover.txt").read_text(encoding="utf-8").splitlines():
        if line := line.split("#")[0].split():
            out.setdefault(int(line[0], 16), []).append((int(line[1]), int(line[2], 0)))
    return out


def early():
    """port/early.txt: {address: [(register, [(offset, whether to follow what is there)], places)]}"""
    out = {}
    for line in (ROOT / "port/early.txt").read_text(encoding="utf-8").splitlines():
        if line.strip() and line[0] != "#":
            m = re.fullmatch(r"([0-9a-f]{8}) r(\d+)((?: \+\d+\*?)*) :((?: -?\d+)+)", line)
            if not m:
                raise SystemExit(f"port/early.txt: {line}")
            out.setdefault(int(m[1], 16), []).append(
                (int(m[2]), [(int(w.strip("+*")), w[-1] == "*") for w in m[3].split()], [int(n) for n in m[4].split()]))
    return out


def written_by_hand(names):
    """What the functions written by hand take, by looking for it in them, and which of the game's they call."""
    text = "\n".join((ROOT / "port" / f).read_text(encoding="utf-8") for f in BY_HAND)
    calls = {int(a, 16) for a in re.findall(r"\bf_([0-9a-f]{8})\b", text)} | \
        {int(a, 16) for a in re.findall(r"\bCALL\(([0-9a-f]{8})", text)}
    out = {}
    for name in names:
        m = re.search(rf"^void n_{re.escape(name)}\(void\) \{{(.*?)^(?=void |static |[A-Z#/]|$)", text, re.M | re.S) if \
            re.search(rf"^void n_{re.escape(name)}\(void\) \{{", text, re.M) else None
        if m:
            body = text[m.start():text.index("\n}", m.start()) if "\n" in m[0][:len(m[0].split("\n")[0]) + 1] and
                        not m[0].split("\n")[0].rstrip().endswith("}") else m.start() + len(m[0].split("\n")[0])]
        elif m := re.search(rf"^.*\b[A-Z]+\({re.escape(name)}\b[^\n]*", text, re.M):
            body = re.search(rf"\({re.escape(name)}\b(.*?)\)(?= *[A-Z]+\(|\s*$)", m[0])[1]
        else:
            raise SystemExit(f"{name} is in native.txt but written nowhere")
        whole = {4 + int(k) for k in re.findall(r"\bA([0-3])\b", body)} | {int(k) for k in re.findall(r"R\.r\[(\d+)\]", body) if int(k) > 3}
        if re.search(r"\b(PORT|THERE|FILE_OR_FAIL)\b", body):
            whole.add(4)
        floats = {int(k) for k in re.findall(r"R\.f\[(\d+)\]", body) if int(k) > 11}
        out[name] = (sum(1 << r for r in whole) | sum(1 << 32 + r for r in floats),
                     sum(1 << r for r in WHOLE_ARGUMENTS.get(name, ())), name in ("__muldi3", "sceLseek64"))
    return out, calls


def main():
    program, names = load(sys.argv[1])
    listed = ROOT / "port/native.txt"
    native = [n.split()[0] for n in listed.read_text().splitlines() if n and n[0] != "#"] if listed.exists() else []
    everything = "--all" in sys.argv  # for the comparison: only what can be compared is replaced
    if everything:
        text = "".join((ROOT / "port" / f).read_text() for f in ("strings.c", "ahead.c"))
        native = [n for n in native if re.search(rf"\bn_{re.escape(n.lstrip('+'))}\(void\)", text)]
    hand, by_hand = written_by_hand([n.lstrip("+") for n in native])
    t = Translator(program, names, native, by_hand)
    if "--results" in sys.argv:
        t.by_hand = set(t.starts)
    t.settle(hand)
    t.write(sys.argv[2], everything)
    traps = t.traps
    print(len(t.starts), "functions,", len(t.extra), "found by address,", len(traps), "need a replacement")
    print(Counter(re.sub(r" at 0x.*| [0-9a-f]{8}| to 0x.*", "", why) for _, _, why in traps).most_common(30))
    for kind, rows in t.problems.items():
        print(kind, len(rows), rows[:12])
    Path(sys.argv[2], "traps.txt").write_text("".join(f"{a:08x} {n}: {why}\n" for a, n, why in traps))


if __name__ == "__main__":
    main()
