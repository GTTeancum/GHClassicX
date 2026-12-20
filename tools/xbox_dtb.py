"""Resolve the static DataArray directives used by the installer."""

import posixpath

from inventory import decode_dtb


class Config:
    def __init__(self, read, defines=(), *, typed=False):
        self.read = read
        self.typed = typed
        self.macros = {name: [] for name in defines}
        self.conditions = []
        self.stack = []

    def load(self, script):
        nodes = self._file(script)
        if self.conditions:
            raise ValueError(f"unclosed conditional in {script}")
        return nodes

    def _file(self, script):
        script = posixpath.normpath(script).lower()
        if (script.startswith(("/", "../")) or script in self.stack or
                len(self.stack) >= 64 or not script.endswith(".dta")):
            raise ValueError(f"invalid include chain {self.stack} -> {script}")
        directory, name = posixpath.split(script)
        path = posixpath.join(directory, "gen", name[:-4] + ".dtb")
        _, (_, nodes), extra = decode_dtb(self.read(path))
        if extra:
            raise ValueError(f"trailing bytes in {path}")
        self.stack.append(script)
        try:
            return self._expand(nodes, directory)
        finally:
            self.stack.pop()

    def _expand(self, nodes, directory):
        result = []
        it = iter(nodes)
        for kind, value in it:
            if kind in (7, 0x23):
                self.conditions.append((value in self.macros) == (kind == 7))
            elif kind in (8, 9):
                if not self.conditions:
                    raise ValueError(f"unmatched conditional in {self.stack[-1]}")
                if kind == 8:
                    self.conditions[-1] = not self.conditions[-1]
                else:
                    self.conditions.pop()
            elif not all(self.conditions):
                continue
            elif kind == 0x20:
                body = next(it, None)
                if not body or body[0] != 0x10:
                    raise ValueError(f"missing macro body for {value}")
                self.macros[value] = self._expand(body[1], directory)
            elif kind == 0x25:
                self.macros.pop(value, None)
            elif kind == 0x21:
                result.extend(self._file(posixpath.join(directory, value)))
            elif kind == 5 and value in self.macros:
                result.extend(self.macros[value])
            elif self.typed and kind not in (0x22, 0x24):
                # Keep atom and container types for static venue compilation.
                if kind in (0x10, 0x11, 0x13):
                    value = self._expand(value, directory)
                result.append((kind, value))
            elif kind == 0x10:
                result.append(self._expand(value, directory))
            elif kind in (0, 1, 5, 0x12):
                result.append(value)
            elif kind not in (0x22, 0x24):
                # Preserve non-literal nodes as opaque values. Never execute scripts.
                result.append((kind, value))
        return result


def field(nodes, key, required=True):
    matches = [node for node in nodes if isinstance(node, list) and node and node[0] == key]
    if len(matches) > 1 or (required and not matches):
        raise ValueError(f"expected one {key} field")
    return matches[0] if matches else None


def value(nodes, key, default=None):
    node = field(nodes, key, required=default is None)
    if node is None:
        return default
    if len(node) != 2:
        raise ValueError(f"expected one value for {key}")
    return node[1]
