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
from inventory import open_volume  # noqa: E402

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


class Translator:
    def __init__(self, program, names, native=()):
        self.p = program
        self.names = dict(names)
        self.native = {n.lstrip("+") for n in native}
        self.kept = {n[1:] for n in native if n[0] == "+"}
        self.gp = self.find_gp()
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

    # ---- one function
    def emit(self, f):
        words, out = self.p.words, []
        labels, uses = set(), Emitter(self, f)
        for pc in range(f.start, f.end, 4):
            t = branch_target(pc, words[pc])
            if t is not None and f.start <= t < f.end:
                labels.add(t)
        for ts in f.tables.values():
            labels.update(ts)
        uses.labels = labels
        uses.entry_only()
        pc = f.start
        while pc < f.end:
            if pc in labels:
                out.append(f"L{pc:x}:;")
            w = words[pc]
            if is_branch(w):
                out.extend(uses.branch(pc, w))
                after = pc + 8
                if pc + 4 in labels and pc + 4 < f.end:
                    if uses.falls:
                        out.append(f"goto L{after:x};")
                        uses.forced.add(after)
                    out.append(f"L{pc + 4:x}:;")
                    out.append(uses.plain(pc + 4, words[pc + 4]))
                pc = after
                if pc in uses.forced and pc not in labels and pc < f.end:
                    out.append(f"L{pc:x}:;")
                continue
            out.append(uses.plain(pc, w))
            pc += 4
        if pc - 8 in uses.forced or uses.falls or not out:
            pass
        if not ends(words, f):
            if f.end in self.functions:
                out.extend(uses.tail(f.end))
            else:
                out.append("ps2_trap(0x%x);" % f.end)
        if f.end in uses.forced:
            out.append(f"L{f.end:x}:;")
            out.extend(uses.tail(f.end) if f.end in self.functions else ["ps2_trap(0x%x);" % f.end])
        return uses.wrap(out)

    def write(self, folder, chunks=96):
        folder = Path(folder)
        folder.mkdir(parents=True, exist_ok=True)
        bodies, traps = [], []
        for a in self.starts:
            f = self.functions[a]
            if f.name in self.native:
                body = f"void n_{f.name}(void);\nvoid f_{a:08x}(void) {{ n_{f.name}(); }}\n"
                if f.name in self.kept:  # the native one calls the original as o_<name>
                    body += self.emit(f).replace(f"f_{a:08x}(void) {{", f"o_{f.name}(void) {{", 1)
                bodies.append((a, body))
                continue
            try:
                bodies.append((a, self.emit(f)))
            except Unsupported as e:
                traps.append((a, f.name, str(e)))
                bodies.append((a, f"void f_{a:08x}(void) {{ ps2_missing(0x{a:x}); }}\n"))
        decl = "".join(f"void f_{a:08x}(void);\n" for a in self.starts)
        decl += "".join(f"void o_{n}(void);\n" for n in sorted(self.kept))
        head = '#pragma once\n#include "ps2.h"\n' + decl
        changed(folder / "functions.h", head)
        total = sum(len(b) for _, b in bodies)
        part, size, files = [], 0, 0
        for a, body in bodies:
            part.append(f"// {self.functions[a].name}\n{body}")
            size += len(body)
            if size >= total / chunks:
                changed(folder / f"code_{files:03d}.c", '#include "functions.h"\n' + "\n".join(part))
                part, size, files = [], 0, files + 1
        if part:
            changed(folder / f"code_{files:03d}.c", '#include "functions.h"\n' + "\n".join(part))
            files += 1
        for old in folder.glob("code_*.c"):
            if int(old.stem[5:]) >= files:
                old.unlink()
        rows = "".join(f"{{0x{a:x}, f_{a:08x}}},\n" for a in self.starts)
        changed(folder / "table.c", '#include "functions.h"\nconst struct ps2_entry ps2_entries[] = {\n' + rows +
                "};\nconst unsigned ps2_entry_count = sizeof ps2_entries / sizeof *ps2_entries;\n")
        (folder / "names.txt").write_text("".join(
            f"{a:08x} {self.functions[a].name}\n" for a in self.starts))
        return traps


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


BC = "xyzw"


class Emitter:
    def __init__(self, t, f):
        self.t, self.f = t, f
        self.lo, self.hi, self.fr, self.vf, self.vi = set(), set(), set(), set(), set()
        self.flags = set()
        self.written, self.fwritten = set(), set()
        self.forced = set()
        self.falls = True
        self.calls = False
        self.skip = set()
        self.early = {}

    # registers
    def g(self, r):
        if r == 0:
            return "0LL"
        if r == GP:
            return f"((s64)0x{self.t.gp:x})"
        self.lo.add(r)
        return f"r{r}"

    def w32(self, r):
        return "0" if r == 0 else f"(s32){self.g(r)}"

    def h(self, r):
        if r == 0:
            return "0ULL"
        if r == GP:
            return "0ULL"
        self.hi.add(r)
        return f"h{r}"

    def set(self, r, value):
        if r == 0:
            return ";"
        self.lo.add(r)
        self.written.add(r)
        tail = f" R.sp = (u32)r{SP};" if r == SP else ""
        return f"r{r} = {value};{tail}"

    def fp(self, r):
        self.fr.add(r)
        return f"f{r}"

    def setf(self, r, value):
        self.fr.add(r)
        self.fwritten.add(r)
        return f"f{r} = {value};"

    def v(self, r):
        self.vf.add(r)
        return f"v{r}"

    def address(self, w):
        base, off = w >> 21 & 31, sx(w & 0xffff)
        if base == 0:
            return f"0x{off & 0xffffffff:x}u"
        if base == GP:
            return f"0x{(self.t.gp + off) & 0xffffffff:x}u"
        return f"(u32){self.g(base)} + {off}" if off else f"(u32){self.g(base)}"

    def entry_only(self):
        """Saves of a caller's registers: stores while they still hold them."""
        words, f = self.t.p.words, self.f
        blocks = {}
        first = {}
        pending = [(f.start, frozenset())]
        seen = {}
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
        self.seen = seen
        for pc, done in seen.items():
            w = words[pc]
            op, rt = w >> 26, w >> 16 & 31
            if op in (31, 63, 43) and w >> 21 & 31 == SP and (rt in SAVED or rt == RA) and rt not in done:
                self.skip.add(pc)
            if op == 57 and w >> 21 & 31 == SP and rt in FSAVED and rt + 32 not in done:
                self.skip.add(pc)
            for r in reads(w):
                if (r in SAVED or r - 32 in FSAVED) and r not in done and pc not in self.skip:
                    first[r] = pc
        self.inherits = first
        del blocks

    # ---- control
    def out_args(self, target=None):
        """Values the callee may take. Unset argument registers cost nothing."""
        s = "".join(f" R.r[{r}] = r{r};" for r in ARGS if r in self.lo)
        return s + "".join(f" R.f[{r}] = f{r};" for r in FARGS if r in self.fr)

    def call(self, target):
        self.calls = True
        self.lo.update((2, 3))
        self.fr.add(0)
        f = self.t.functions.get(target)
        if f is None:
            raise Unsupported(f"call to {target:#x}")
        return [f"ARGS f_{target:08x}(); r2 = R.r[2]; r3 = R.r[3]; f0 = R.f[0];"]

    def tail(self, target):
        self.calls = True
        if target not in self.t.functions:
            raise Unsupported(f"jump to {target:#x}")
        return [f"ARGS f_{target:08x}(); return;"]

    def branch(self, pc, w):
        op, rs, rt = w >> 26, w >> 21 & 31, w >> 16 & 31
        words, f = self.t.p.words, self.f
        self.falls = True
        slot_pc = pc + 4
        slot = words.get(slot_pc) if slot_pc in words else None
        if slot is None or is_branch(slot):
            raise Unsupported("branch in a delay slot")
        delay = self.plain(slot_pc, slot)
        if op == 0:
            if w & 63 == 9:
                return [f"{{ u32 t = {self.w32(rs)}; {delay}"] + self.indirect(False) + ["}"]
            self.falls = False
            if rs == RA:
                return [delay, "RETURN"]
            if pc in f.tables:
                cases = {}
                for t in f.tables[pc]:
                    cases[t] = None
                body = " ".join(f"case 0x{t:x}: goto L{t:x};" for t in cases)
                return [f"{{ u32 t = {self.w32(rs)}; {delay} switch (t) {{ {body} default: ps2_trap(0x{pc:x}); return; }} }}"]
            return [f"{{ u32 t = {self.w32(rs)}; {delay}"] + self.indirect(True) + ["}"]
        if op == 3:
            t = (pc & 0xf0000000) | (w & 0x3ffffff) << 2
            return [delay] + self.call(t)
        if op == 2:
            self.falls = False
            t = branch_target(pc, w)
            if f.start <= t < f.end:
                return [delay, f"goto L{t:x};"]
            return [delay] + self.tail(t)
        a, b = self.g(rs), self.g(rt) if op != 1 else ""
        likely = op in (20, 21, 22, 23)
        if op == 1:
            if rt in (16, 17):
                raise Unsupported("branch and link")
            cond = f"{a} {'>=' if rt & 1 else '<'} 0"
            likely = rt in (2, 3)
        elif op == 17:
            kind = w >> 16 & 3
            self.flags.add("fc")
            cond, likely = "fc" if kind & 1 else "!fc", kind >= 2
        else:
            k = op & 3
            cond = {0: f"{a} == {b}", 1: f"{a} != {b}", 2: f"{a} <= 0", 3: f"{a} > 0"}[k]
        t = branch_target(pc, w)
        always = op in (4, 20) and rs == rt
        jump = [f"goto L{t:x};"] if f.start <= t < f.end else self.tail(t)
        if always:
            self.falls = False
            return [delay] + jump
        if likely:
            return [f"if ({cond}) {{ {delay}"] + jump + ["}"]
        return [f"{{ int c = {cond}; {delay} if (c) {{"] + jump + ["} }"]

    def indirect(self, last):
        self.calls = True
        self.lo.update((2, 3))
        self.fr.add(0)
        return ["ARGS ps2_call(t);" + (" return;" if last else " r2 = R.r[2]; r3 = R.r[3]; f0 = R.f[0];")]

    # ---- everything else
    def plain(self, pc, w):
        if w == 0 or pc in self.skip:
            return ";"
        op, rs, rt, rd, sa, fn = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w >> 6 & 31, w & 63
        imm = sx(w & 0xffff)
        g, w32 = self.g, self.w32
        if op == 0:
            return self.special(fn, rs, rt, rd, sa)
        if op == 1 and rt == 24:
            return ";"  # mtsab, used only with qfsrv
        if op in (8, 9):
            if rs == 0:
                return self.set(rt, f"{imm}")
            if rs == GP:
                return self.set(rt, f"(s32)0x{(self.t.gp + imm) & 0xffffffff:x}")
            return self.set(rt, f"(s32)((u32){g(rs)} + {imm})")
        if op == 10:
            return self.set(rt, f"{g(rs)} < {imm}")
        if op == 11:
            return self.set(rt, f"(u64){g(rs)} < (u64){imm}LL")
        if op == 12:
            return self.set(rt, f"{g(rs)} & 0x{w & 0xffff:x}")
        if op == 13:
            return self.set(rt, f"{g(rs)} | 0x{w & 0xffff:x}")
        if op == 14:
            return self.set(rt, f"{g(rs)} ^ 0x{w & 0xffff:x}")
        if op == 15:
            return self.set(rt, f"(s32)0x{(w & 0xffff) << 16:x}")
        if op in (24, 25):
            return self.set(rt, f"(s64)((u64){g(rs)} + {imm}LL)")
        if op in (26, 27, 34, 38, 44, 45, 42, 46):
            return self.unaligned(pc, w, op, rt)
        at = self.address(w)
        load = {32: "S8", 33: "S16", 35: "S32", 36: "U8", 37: "U16", 39: "U32", 55: "S64"}
        if op in load:
            return self.set(rt, f"{load[op]}({at})")
        store = {40: ("U8", "u8"), 41: ("U16", "u16"), 43: ("U32", "u32"), 63: ("S64", "s64")}
        if op in store:
            m, c = store[op]
            return f"{m}({at}) = ({c}){g(rt)};"
        if op == 30:
            if rt == 0:
                return ";"
            self.lo.add(rt), self.hi.add(rt), self.written.add(rt)
            return f"{{ u32 a = ({at}) & ~15u; r{rt} = S64(a); h{rt} = S64(a + 8); }}"
        if op == 31:
            return f"{{ u32 a = ({at}) & ~15u; S64(a) = {g(rt)}; S64(a + 8) = {self.h(rt)}; }}"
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
                    at = f"(u32){self.g(base)} + {low}"
                    load = op in (26, 27, 34, 38)
                    if load:
                        # Both halves are read by the later one, unless the base is overwritten.
                        lead = step == 4
                        if rt == base:
                            if lead:
                                self.early[b] = True
                                return self.set(rt, f"{'S64' if span == 7 else 'S32'}({at})")
                            return ";"
                        return ";" if lead else self.set(rt, f"{'S64' if span == 7 else 'S32'}({at})")
                    if step == 4:
                        return ";"
                    return f"{'S64' if span == 7 else 'U32'}({at}) = {'(s64)' if span == 7 else '(u32)'}{self.g(rt)};"
                d = defines(x)
                if base in d or rt in d:
                    break
        at = self.address(w)
        name = {26: "ldl", 27: "ldr", 34: "lwl", 38: "lwr", 44: "sdl", 45: "sdr", 42: "swl", 46: "swr"}[op]
        if op in (26, 27, 34, 38):
            return self.set(rt, f"ps2_{name}({at}, {self.g(rt)})")
        return f"ps2_{name}({at}, {self.g(rt)});"

    def special(self, fn, rs, rt, rd, sa):
        g, s = self.g, self.set
        if fn in (0, 2, 3):
            return s(rd, {0: f"(s32)((u32){g(rt)} << {sa})", 2: f"(s32)((u32){g(rt)} >> {sa})",
                          3: f"(s32){g(rt)} >> {sa}"}[fn])
        if fn in (4, 6, 7):
            n = f"((u32){g(rs)} & 31)"
            return s(rd, {4: f"(s32)((u32){g(rt)} << {n})", 6: f"(s32)((u32){g(rt)} >> {n})",
                          7: f"(s32){g(rt)} >> {n}"}[fn])
        if fn in (10, 11):
            return f"if ({g(rt)} {'==' if fn == 10 else '!='} 0) {s(rd, g(rs))}" if rd else ";"
        if fn == 12:
            raise Unsupported("system call")
        if fn == 13:
            return "ps2_break();"
        if fn == 52:
            return f"if ({g(rs)} == {g(rt)}) ps2_break();"
        if fn == 15:
            return ";"
        if fn in (16, 18):
            self.flags.add("hl")
            return s(rd, "hi" if fn == 16 else "lo")
        if fn in (17, 19):
            self.flags.add("hl")
            return f"{'hi' if fn == 17 else 'lo'} = {g(rs)};"
        if fn in (20, 22, 23):
            n = f"((u32){g(rs)} & 63)"
            return s(rd, {20: f"(s64)((u64){g(rt)} << {n})", 22: f"(s64)((u64){g(rt)} >> {n})",
                          23: f"{g(rt)} >> {n}"}[fn])
        if fn in (24, 25):
            self.flags.add("hl")
            c = "(s64)(s32)" if fn == 24 else "(u64)(u32)"
            return f"{{ s64 p = (s64)({c}{g(rs)} * {c}{g(rt)}); lo = (s32)p; hi = (s32)(p >> 32); }} {s(rd, 'lo')}"
        if fn in (26, 27):
            self.flags.add("hl")
            return f"ps2_div{'u' if fn == 27 else ''}({self.w32(rs)}, {self.w32(rt)}, &lo, &hi);"
        if fn in (32, 33, 34, 35):
            return s(rd, f"(s32)((u32){g(rs)} {'+' if fn < 34 else '-'} (u32){g(rt)})")
        if fn in (36, 37, 38):
            return s(rd, f"{g(rs)} {'&|^'[fn - 36]} {g(rt)}")
        if fn == 39:
            return s(rd, f"~({g(rs)} | {g(rt)})")
        if fn == 42:
            return s(rd, f"{g(rs)} < {g(rt)}")
        if fn == 43:
            return s(rd, f"(u64){g(rs)} < (u64){g(rt)}")
        if fn in (44, 45, 46, 47):
            if fn < 46 and rt == 0:
                return s(rd, g(rs))
            if fn < 46 and rs == 0:
                return s(rd, g(rt))
            return s(rd, f"(s64)((u64){g(rs)} {'+' if fn < 46 else '-'} (u64){g(rt)})")
        if fn in (56, 58, 59, 60, 62, 63):
            n = sa + (32 if fn >= 60 else 0)
            return s(rd, {0: f"(s64)((u64){g(rt)} << {n})", 2: f"(s64)((u64){g(rt)} >> {n})",
                          3: f"{g(rt)} >> {n}"}[fn & 3])
        raise Unsupported(f"special {fn}")

    def cop1(self, w, fmt, ft, fs, fd, fn):
        fp = self.fp
        if fmt == 0:
            return self.set(ft, f"(s32)ps2_bits({fp(fs)})")
        if fmt == 4:
            return self.setf(fs, f"ps2_float((u32){self.g(ft)})")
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
            self.lo.add(rt), self.hi.add(rt), self.written.add(rt)
            return f"ps2_from_vec({v(rd)}, &r{rt}, &h{rt});"
        if rs == 5:
            return f"{v(rd)} = ps2_to_vec({self.g(rt)}, {self.h(rt)});" if rd else ";"
        if rs == 2 and rd == 22:
            self.flags.add("q")
            return self.set(rt, "(s32)ps2_bits(q)")
        if rs == 6 and rd == 22:
            self.flags.add("q")
            return f"q = ps2_float((u32){self.g(rt)});"
        if rs == 6 and rd == 21:
            self.flags.add("vi")
            return f"vi = ps2_float((u32){self.g(rt)});"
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
            self.lo.add(rd), self.hi.add(rd), self.written.add(rd)
            return text + f"r{rd} = x; h{rd} = y; }}"
        if fn == 0:
            self.flags.add("hl")
            return (f"{{ s64 p = (s64)((u64)(u32)lo | (u64)hi << 32) + (s64)(s32){g(rs)} * (s32){g(rt)}; "
                    f"lo = (s32)p; hi = (s32)(p >> 32); }} {self.set(rd, 'lo')}")
        if fn in (24, 25):
            self.flags.add("hl1")
            c = "(s64)(s32)" if fn == 24 else "(u64)(u32)"
            return (f"{{ s64 p = (s64)({c}{g(rs)} * {c}{g(rt)}); lo1 = (s32)p; hi1 = (s32)(p >> 32); }} "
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

    def whole_copies(self, out):
        """Where 16 bytes are only carried from one place to another, carry them as one."""
        taken, q = {}, set()  # register: the line that loaded it
        out = list(out)
        for i, line in enumerate(out):
            if m := COPY_IN.fullmatch(line):
                taken[m[2]] = i
                continue
            if (m := COPY_OUT.fullmatch(line)) and m[2] in taken:
                r = m[2]
                j = taken[r]
                if r not in q or f"q{r} = " not in out[j]:
                    out[j] = out[j][:-2] + f" q{r} = VEC(a); }}"
                    q.add(r)
                out[i] = f"{{ u32 a = ({m[1]}) & ~15u; VEC(a) = q{r}; }}"
                continue
            if re.match(r"L\w+:", line) or "ARGS" in line or "f_" in line or "ps2_call" in line or "n_" in line:
                taken.clear()
            for r in [r for r in taken if re.search(rf"\b[rh]{r} = ", line)]:
                del taken[r]
        self.wide = q
        return out

    def wrap(self, out):
        f = self.f
        out = self.whole_copies(out)
        args = [r for r in ARGS if r in self.lo]
        fargs = [r for r in FARGS if r in self.fr]
        decl = []
        for r in sorted(self.lo):
            if r == SP:
                decl.append(f"s64 r{SP} = (s32)R.sp;")
            elif r in ARGS or r == 2 or (r in SAVED and r in self.inherits):
                decl.append(f"s64 r{r} = R.r[{r}];")
            else:
                decl.append(f"s64 r{r} = 0;")
        decl += [f"u64 h{r} = 0;" for r in sorted(self.hi)]
        for r in sorted(self.fr):
            decl.append(f"float f{r} = {'R.f[%d]' % r if r in FARGS or r + 32 in self.inherits else '0'};")
        for r in sorted(self.vf):
            decl.append(f"vec v{r} = {{0, 0, 0, {1 if r == 0 else 0}}};")
        decl += [f"vec q{r} = {{0}};" for r in sorted(self.wide)]
        for name, text in (("hl", "s64 lo = 0, hi = 0;"), ("hl1", "s64 lo1 = 0, hi1 = 0;"), ("fc", "int fc = 0;"), ("acc", "float acc = 0;"),
                           ("va", "vec va = {0, 0, 0, 0};"), ("q", "float q = 0;"), ("vi", "float vi = 0;")):
            if name in self.flags:
                decl.append(text)
        give = "".join(f" R.r[{r}] = r{r};" for r in args) + "".join(f" R.f[{r}] = f{r};" for r in fargs)
        ret = "".join(f" R.r[{r}] = r{r};" for r in (2, 3) if r in self.lo) + (" R.f[0] = f0;" if 0 in self.fr else "")
        moved = SP in self.written
        if moved:
            ret += " R.sp = entry_sp;"
            decl.append("u32 entry_sp = R.sp;")
        body = "\n".join(line.replace("ARGS", give, 1) if line.startswith("ARGS") else
                         line.replace("RETURN", "{" + ret + " return; }") if line == "RETURN" else line
                         for line in out if line != ";")
        # A tail call leaves with this function's frame already released.
        return f"void f_{f.start:08x}(void) {{\n{' '.join(decl)}\n{body}\n}}\n"


COPY_IN = re.compile(r"\{ u32 a = \((.*)\) & ~15u; r(\d+) = S64\(a\); h\2 = S64\(a \+ 8\); \}")
COPY_OUT = re.compile(r"\{ u32 a = \((.*)\) & ~15u; S64\(a\) = r(\d+); S64\(a \+ 8\) = h\2; \}")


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


def main():
    program, names = load(sys.argv[1])
    listed = ROOT / "port/native.txt"
    native = [n.split()[0] for n in listed.read_text().splitlines() if n and n[0] != "#"] if listed.exists() else []
    t = Translator(program, names, native)
    traps = t.write(sys.argv[2])
    print(len(t.starts), "functions,", len(t.extra), "found by address,", len(traps), "need a replacement")
    print(Counter(re.sub(r" at 0x.*| [0-9a-f]{8}| to 0x.*", "", why) for _, _, why in traps).most_common(30))
    for kind, rows in t.problems.items():
        print(kind, len(rows), rows[:12])
    Path(sys.argv[2], "traps.txt").write_text("".join(f"{a:08x} {n}: {why}\n" for a, n, why in traps))


if __name__ == "__main__":
    main()
