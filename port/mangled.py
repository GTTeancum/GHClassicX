"""How many whole numbers and how many floats a function takes, from its name as GH2's compiler wrote it.

    Poll__9PerformerfRC7SongPos -> 2 and 1: the Performer and a reference; a float
"""


class Unclear(Exception):
    pass


def number(s, i):
    j = i
    while j < len(s) and s[j].isdigit():
        j += 1
    if i == j:
        raise Unclear(s[i:])
    return int(s[i:j]), j


def named(s, i):
    """Past a class name: 9Performer, Q23Hmx6Object, t6vector2Z3KeyZ5Alloc."""
    if s[i] == "Q":
        if s[i + 1] == "_":
            n, i = number(s, i + 2)
            i += 1
        else:
            n, i = int(s[i + 1]), i + 2
        for _ in range(n):
            i = named(s, i)
        return i
    if s[i] == "t":
        n, i = number(s, i + 1)
        i += n
        n, i = (int(s[i]), i + 1) if s[i] != "_" else (_ for _ in ()).throw(Unclear(s))
        for _ in range(n):
            if s[i] == "Z":
                _, i = kind(s, i + 1, [])
            else:  # a value: its type, then the number
                _, i = kind(s, i, [])
                if s[i] == "m":
                    i += 1
                while i < len(s) and s[i].isdigit():
                    i += 1
                    break
        return i
    n, i = number(s, i)
    if i + n > len(s):
        raise Unclear(s)
    return i + n


def kind(s, i, before):
    """One parameter: f for one in a float register; in a whole-number one i for 32 bits, l for all 64, s where the name
    does not tell (an enumeration or a small object, a template's own type)."""
    if i >= len(s):
        raise Unclear(s)
    c = s[i]
    if c in "CVUSu":
        return kind(s, i + 1, before)
    if c in "PRp":
        if s[i + 1] in "FA" or s[i + 1:i + 3] == "CF":
            return "i", function(s, i + 2) if s[i + 1] == "F" else array(s, i + 1)
        return "i", kind(s, i + 1, before)[1]
    if c == "M":
        i = named(s, i + 1)
        while s[i] in "CV":
            i += 1
        return "i", function(s, i + 1) if s[i] == "F" else kind(s, i, before)[1]
    if c == "A":
        return "i", array(s, i)
    if c == "G":
        return "s", named(s, i + 1)
    if c == "X":
        return "s", i + 3
    if c == "T":
        n, i = (number(s, i + 2)[0], number(s, i + 2)[1] + 1) if s[i + 1] == "_" else (int(s[i + 1]), i + 2)
        return before[n] if n < len(before) else "i", i
    if c == "f":
        return "f", i + 1
    if c in "bcwsi":
        return "i", i + 1
    if c == "v":
        return "v", i + 1
    if c in "lxdr":
        return "l", i + 1
    if c in "Qt" or c.isdigit():
        return "s", named(s, i)
    raise Unclear(s[i:])


def array(s, i):
    _, i = number(s, i + 1)
    return kind(s, i + 1, [])[1]


def function(s, i):
    """Past the parameters and result of a function a pointer points to."""
    while s[i] != "_":
        _, i = kinds(s, i, [], one=True)
    return kind(s, i + 1, [])[1]


def kinds(s, i, out, one=False):
    while i < len(s) and s[i] != "_":
        if s[i] == "e":
            raise Unclear("takes any number")
        if s[i] == "N":
            n, m = int(s[i + 1]), int(s[i + 2])
            out += [out[m] if m < len(out) else "i"] * n
            i += 3
        else:
            k, i = kind(s, i, out)
            out.append(k)
        if one:
            return out, i
    return out, i


def takes(name):
    """(the kinds of the whole numbers in order, how many floats) at most, or None where the name does not say. A
    function that gives back an object is told where to put it first, which its name leaves out."""
    if name.startswith("__tf"):
        return "", 0
    if name.startswith("_$_"):
        return "ii", 0
    try:
        maker = name.startswith("__") and (name[2:3].isdigit() or name[2:3] in "Qt")
        at = 0 if maker else name.find("__", 1)
        while name[at + 2:at + 3] == "_":
            at += 1
        if at < 0:
            return None
        s, i, out = name[at + 2:], 0, []
        if s[0] == "F":
            i = 1
        elif s[0] == "H":
            n, i = int(s[1]), 2
            for _ in range(n):
                if s[i] == "Z":
                    _, i = kind(s, i + 1, [])
                else:
                    return None
            i += 1
        else:
            while s[i] in "CV":
                i += 1
            i = named(s, i)
            out.append("i")
        if maker:
            out.append("i")  # whether to make the shared bases, when there are any
        while i < len(s) and s[i] != "_":
            if s[i] == "e":
                return None
            _, i = kinds(s, i, out, one=True)
        out = [k for k in out if k != "v"]
        if i != len(s) and s[0] != "H":
            return None
        floats = out.count("f") + (out.count("s") if s[0] == "H" else 0)
        return "".join(k for k in out if k != "f"), floats
    except (Unclear, IndexError, ValueError, KeyError):
        return None
