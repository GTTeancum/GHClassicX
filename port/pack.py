"""Make a vertex program quicker with the same results: the compiler neither
writes a place and a register at once nor uses the chip's second unit, and
has steps wait for the one before.
Works on the chip's own words, four to a step; port/shaders.py checks each."""
import random
import struct

FIELDS = {  # word, lowest bit, width
    "ilu": (1, 25, 3), "mac": (1, 21, 4), "const": (1, 13, 8), "input": (1, 9, 4),
    "an": (1, 8, 1), "as": (1, 0, 8), "ar": (2, 28, 4), "am": (2, 26, 2),
    "bn": (2, 25, 1), "bs": (2, 17, 8), "br": (2, 13, 4), "bm": (2, 11, 2),
    "cn": (2, 10, 1), "cs": (2, 2, 8), "crh": (2, 0, 2), "crl": (3, 30, 2), "cm": (3, 28, 2),
    "mmask": (3, 24, 4), "r": (3, 20, 4), "imask": (3, 16, 4), "omask": (3, 12, 4), "orb": (3, 11, 1),
    "out": (3, 3, 8), "omux": (3, 2, 1), "rel": (3, 1, 1), "end": (3, 0, 1)}
MOV, MUL, ADD, MAD, DP3, DPH, DP4, DST, MIN, MAX, SLT, SGE = range(1, 13)
IMOV, RCP, RCC, RSQ = 1, 2, 3, 4
READS = {0: "", MOV: "a", MUL: "ab", ADD: "ac", MAD: "abc", DP3: "ab", DPH: "ab", DP4: "ab", MIN: "ab", MAX: "ab", SLT: "ab", SGE: "ab"}
REGISTER, INPUT, CONSTANT = 1, 2, 3
SAME = 0x1b  # x y z w


def decode(row):
    s = {n: row[w] >> b & (1 << k) - 1 for n, (w, b, k) in FIELDS.items()}
    s["cr"] = s.pop("crh") << 2 | s.pop("crl")
    if s["mac"] not in READS or s["ilu"] > RSQ or s["rel"]:
        raise ValueError(f"a step of an unknown kind: {s}")
    return s


def encode(s):
    s = dict(s, crh=s["cr"] >> 2, crl=s["cr"] & 3)
    row = [0, 0, 0, 0]
    for n, (w, b, k) in FIELDS.items():
        assert 0 <= s[n] < 1 << k
        row[w] |= s[n] << b
    return row


def lanes(swizzle):
    return [swizzle >> 6 & 3, swizzle >> 4 & 3, swizzle >> 2 & 3, swizzle & 3]


def bits(mask):  # 8 is x
    return [i for i in range(4) if mask & 8 >> i]


def used(s, letter):  # the parts of an operand that count
    unit = s["mac"]
    if letter == "c" and s["ilu"]:
        at = range(4) if s["ilu"] == IMOV else [0]
        if s["ilu"] == IMOV:
            at = bits(s["imask"] | (s["omask"] if s["omux"] else 0))
        return [lanes(s["cs"])[i] for i in at]
    if unit in (DP3, DPH, DP4):
        at = [0, 1, 2] if unit == DP3 or unit == DPH and letter == "a" else [0, 1, 2, 3]
    else:
        at = bits(s["mmask"] | (s["omask"] if not s["omux"] else 0))
    return [lanes(s[letter + "s"])[i] for i in at]


def operands(s):
    return READS[s["mac"]] + ("c" if s["ilu"] and "c" not in READS[s["mac"]] else "")


def reads(s):  # {(register, part)}
    return {(s[k + "r"], p) for k in operands(s) if s[k + "m"] == REGISTER for p in used(s, k)}


def writes(s):
    done = {(s["r"], p) for p in bits(s["mmask"])}
    return done | {(1 if s["mac"] else s["r"], p) for p in bits(s["imask"])}


def ports(s):  # one constant and one input to a step
    return ({s["const"]} if any(s[k + "m"] == CONSTANT for k in operands(s)) else set(),
            {s["input"]} if any(s[k + "m"] == INPUT for k in operands(s)) else set())


def outputs(s):
    return {(s["out"], p) for p in bits(s["omask"])}


def run(program, inputs, constants):
    f = lambda v: struct.unpack("f", struct.pack("f", v))[0]
    r, o = [[0.0] * 4 for _ in range(13)], {}
    for s in program:
        def get(k):
            kind = s[k + "m"]
            v = r[s[k + "r"]] if kind == REGISTER else inputs[s["input"]] if kind == INPUT else constants[s["const"]]
            v = [v[i] for i in lanes(s[k + "s"])]
            return [-q for q in v] if s[k + "n"] else v
        got = {k: get(k) for k in operands(s)}
        a, b, c = (got.get(k, [0.0] * 4) for k in "abc")
        m = s["mac"]
        dot = lambda n: [f(sum(a[i] * b[i] for i in range(n)))] * 4
        first = (None if not m else a if m == MOV else [f(x * y) for x, y in zip(a, b)] if m == MUL else [f(x + y) for x, y in zip(a, c)] if m == ADD
                 else [f(f(x * y) + z) for x, y, z in zip(a, b, c)] if m == MAD else dot(3) if m == DP3 else dot(4) if m == DP4
                 else [f(dot(3)[0] + b[3])] * 4 if m == DPH else [min(x, y) for x, y in zip(a, b)] if m == MIN else [max(x, y) for x, y in zip(a, b)] if m == MAX
                 else [float(x < y) for x, y in zip(a, b)] if m == SLT else [float(x >= y) for x, y in zip(a, b)])
        i = s["ilu"]
        second = None if not i else c if i == IMOV else [f(1 / c[0] if c[0] else 1e38)] * 4 if i in (RCP, RCC) else [f(abs(c[0]) ** -.5 if c[0] else 1e38)] * 4
        for p in bits(s["mmask"]): r[s["r"]][p] = first[p]
        for p in bits(s["imask"]): r[1 if m else s["r"]][p] = second[p]
        for p in bits(s["omask"]):
            v = (second if s["omux"] else first)[p]
            o[s["out"], p] = v
            if s["out"] == 0: r[12][p] = v  # the position can be read back
    return o


def live_after(program):  # what is still to be read after each step
    live, all_ = set(), []
    for s in reversed(program):
        all_.append(set(live))
        live = (live - writes(s)) | reads(s)
    return all_[::-1]


def swap(program, a, b):  # one register for another, all through
    turn = {a: b, b: a}
    for s in program:
        for k in "abc":
            if s[k + "m"] == REGISTER: s[k + "r"] = turn.get(s[k + "r"], s[k + "r"])
        if s["mmask"] or s["imask"]: s["r"] = turn.get(s["r"], s["r"])


def write_at_once(p):  # "place = register" goes into the step that made the register
    for j, s in enumerate(p):
        if s["mac"] != MOV or s["ilu"] or s["mmask"] or s["am"] != REGISTER or s["an"]: continue
        want = bits(s["omask"])
        if any(lanes(s["as"])[q] != q for q in want): continue
        for i in range(j - 1, -1, -1):
            w = p[i]
            if any((s["ar"], q) in writes(w) for q in want):
                by_mac = w["mac"] and w["r"] == s["ar"] and all(q in bits(w["mmask"]) for q in want)
                if by_mac and not w["omask"] and not any(outputs(t) & outputs(s) for t in p[i:j]):
                    w.update(omask=s["omask"], out=s["out"], orb=1, omux=0)
                    del p[j]
                    return True
                break
    return False


FREE = {MOV, MUL, DP3, DP4, DPH, MIN, MAX, SLT, SGE}  # leave the second unit its operand


def pair(p):  # a step the second unit can do goes along with another
    for j, s in enumerate(p):
        # Copies could go there too, by what is known of the chip, but on a real
        # one the picture came out wrong: notes lost their colour.
        if s["mac"] or s["ilu"] == IMOV: continue
        second = dict(s)
        if second["imask"] and second["r"] != 1: continue
        for i in list(range(j - 1, -1, -1)) + list(range(j + 1, len(p))):
            t = p[i]
            # Nothing between may make what it reads, or touch what it makes.
            between = p[i + 1:j] if i < j else p[j + 1:i]
            if any(writes(b) & (reads(s) | writes(s)) or reads(b) & writes(s) or outputs(b) & outputs(s) for b in between): break
            if t["mac"] not in FREE or t["ilu"] or t["omask"] and second["omask"]: pass
            elif i < j and writes(t) & reads(s) or i > j and reads(t) & writes(s) or writes(t) & writes(s) or outputs(t) & outputs(s): pass
            else:
                n = dict(t, ilu=second["ilu"], cm=second["cm"], cr=second["cr"], cs=second["cs"], cn=second["cn"], imask=second["imask"])
                cs, vs = (x | y for x, y in zip(ports(t), ports(second)))
                if len(cs) <= 1 and len(vs) <= 1:
                    if cs: n["const"] = min(cs)
                    if vs: n["input"] = min(vs)
                    if second["omask"]: n.update(omask=second["omask"], out=second["out"], orb=1, omux=1)
                    p[i] = n
                    del p[j]
                    return True
            if writes(t) & (reads(s) | writes(s)) or reads(t) & writes(s) or outputs(t) & outputs(s): break
    return False


# --- The order of the steps ---
# A step that needs what the one just before it made waits a step's time for
# it. The order that waits least does the same sums, only sooner.
def made(s):  # each thing a step makes: how, in which register, which parts
    if s["mmask"]: yield "mac", s["r"], bits(s["mmask"])
    if s["imask"]: yield "ilu", 1 if s["mac"] else s["r"], bits(s["imask"])
    if s["omask"] and s["out"] == 0: yield "place", 12, bits(s["omask"])


def waits(program):
    parts = lambda s: {(r, q) for _, r, at in made(s) for q in at}
    return sum(bool(parts(a) & reads(b)) for a, b in zip(program, program[1:]))


class Order:
    def __init__(self, program):
        self.p, n = program, len(program)
        self.home, self.makes, self.takes = {}, [], []  # what is read together stays in one register
        holds, after, self.needs = {}, [set() for _ in range(n)], [set() for _ in range(n)]
        for j, s in enumerate(program):
            self.takes.append({})
            for k in operands(s):
                if s[k + "m"] != REGISTER: continue
                from_ = [holds[s[k + "r"], q] for q in set(used(s, k))]
                for d in from_:
                    self.needs[j].add(d[0])
                    self.join(d, from_[0])
                self.takes[j][k] = from_
            self.makes.append([(j, how) for how, _, _ in made(s)])
            for how, r, at in made(s):
                self.home[j, how] = (j, how)
                for q in at: holds[r, q] = (j, how)
        # Within one register the old number must have been read before the next is written.
        last, readers, wrote = {}, {}, {}
        for j, s in enumerate(program):
            for k in self.takes[j]:
                for q in set(used(s, k)): readers.setdefault((self.find(self.takes[j][k][0]), q), set()).add(j)
            for how, _, at in made(s):
                for q in at:
                    x = self.find((j, how)), q
                    after[j] |= readers.pop(x, set()) - {j} | ({last[x]} if x in last else set())
                    last[x] = j
            for x in outputs(s):
                if x in wrote: after[j].add(wrote[x])
                wrote[x] = j
        self.before = [a | b for a, b in zip(after, self.needs)]
        self.then = [[j for j in range(n) if i in self.before[j]] for i in range(n)]
        self.far = [0] * n  # steps' time from here to the end
        for i in reversed(range(n)):
            self.far[i] = 1 + max([self.far[j] + (i in self.needs[j]) for j in self.then[i]], default=0)

    def find(self, d):
        while self.home[d] != d: d = self.home[d]
        return d

    def join(self, a, b): self.home[self.find(a)] = self.find(b)

    def one(self, pick, spread):
        left, order = [len(b) for b in self.before], []
        weight = [f + pick.uniform(0, spread) for f in self.far]
        ready = [i for i, b in enumerate(left) if not b]
        while ready:
            free = [i for i in ready if not order or order[-1] not in self.needs[i]] or ready
            i = max(free, key=lambda i: weight[i])
            ready.remove(i)
            order.append(i)
            for j in self.then[i]:
                left[j] -= 1
                if not left[j]: ready.append(j)
        return order

    def registers(self, order):  # a program in this order, or None if twelve are too few
        at = {i: t for t, i in enumerate(order)}
        spans, fixed = {}, {}
        ends = {}
        for j, s in enumerate(self.p):
            for k, from_ in self.takes[j].items():
                for q in set(used(s, k)):
                    d = next(d for d in from_ if any(how == d[1] and q in parts for how, _, parts in made(self.p[d[0]])) and self.holds(d, q, j))
                    ends[d, q] = max(ends.get((d, q), 0), at[j])
        for j, s in enumerate(self.p):
            for how, r, parts in made(s):
                g = self.find((j, how))
                if how == "place" or how == "ilu" and s["mac"]: 
                    if fixed.setdefault(g, r) != r: return None
                for q in parts: spans.setdefault(g, []).append((q, at[j], max(ends.get(((j, how), q), 0), at[j])))
        full, place = {}, {}
        for g in sorted(spans, key=lambda g: (g not in fixed, min(s[1] for s in spans[g]))):
            for r in [fixed[g]] if g in fixed else [2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0, 1]:
                taken = full.setdefault(r, [])
                if all(q != q2 or (a >= e2 and a != a2) or (a2 >= e and a != a2) for q, a, e in spans[g] for q2, a2, e2 in taken):
                    taken += spans[g]
                    place[g] = r
                    break
            else: return None
        out = []
        for i in order:
            s = dict(self.p[i])
            for k, from_ in self.takes[i].items(): s[k + "r"] = place[self.find(from_[0])]
            for how, _, _ in made(self.p[i]):
                if how == "mac" or how == "ilu" and not s["mac"]: s["r"] = place[self.find((i, how))]
            out.append(s)
        return out

    def holds(self, d, q, j):  # d is what step j finds in part q, not something older
        return not any(d[0] < i < j and self.find((i, how)) == self.find(d) and q in parts for i in range(d[0] + 1, j) for how, _, parts in made(self.p[i]))


def reorder(program, pick):
    o, best = Order(program), program
    least = max(len(program), max(o.far)) - len(program)
    for n in range(400):
        order = o.one(pick, n % 8)
        cost = sum(a in o.needs[b] for a, b in zip(order, order[1:]))
        if cost >= waits(best): continue
        best = o.registers(order) or best
        if waits(best) <= least: break
    return best


def pack(rows, seed=0):
    before = [decode(r) for r in rows]
    best = None
    for other in [None] + list(range(12)):  # the second unit beside the first only writes register 1
        p = [dict(s, end=0) for s in before]
        if other is not None and other != 1: swap(p, 1, other)
        while write_at_once(p) or pair(p): pass
        if best is None or len(p) < len(best): best = p
    pick = random.Random(seed)
    best = [dict(s) for s in reorder(best, pick)]
    best[-1]["end"] = 1
    for n in range(300):
        inputs = {i: [pick.uniform(-2, 2) for _ in range(4)] for i in range(16)}
        constants = {i: [pick.uniform(-2, 2) for _ in range(4)] for i in range(192)}
        a, b = run(before, inputs, constants), run(best, inputs, constants)
        assert a == b, (n, a, b)
    return [encode(s) for s in best]
