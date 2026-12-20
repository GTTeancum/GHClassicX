"""Resolve venue triggers once, preserving chart order at equal sample times."""

from dataclasses import dataclass, replace
from math import isfinite
from struct import pack, pack_into, unpack_from
from zlib import crc32

from xbox_charts import HEADER, EVENT
from xbox_dtb import Config
from xbox_highway import CameraBox
from xbox_motion import FrameFilter


@dataclass(frozen=True)
class Switch:
    """GH1 switch_anim uses 480 units per beat, switch_anim_rt uses milliseconds."""
    target: bytes
    start: float
    end: float
    loop: bool = False
    realtime: bool = False
    scale: float = 1.
    blend: float = 0.
    duration: float | None = None
    from_current: bool = False

    def encode(self, slots):
        if (self.target not in slots or self.blend < 0 or
                not all(map(isfinite, (self.start, self.end, self.scale, self.blend)))):
            raise ValueError("invalid animation switch")
        if self.duration is not None:
            if (not isfinite(self.duration) or self.duration < 0 or self.loop or self.blend
                    or self.scale != 1 or (self.from_current and self.realtime)):
                raise ValueError("invalid animation task")
            if not self.duration:
                return Switch(self.target, self.end, self.end).encode(slots)
            flags = 4 | (2 if self.realtime else 0) | (8 if self.from_current else 0)
            return pack("<I4fI", slots[self.target], self.start, self.end, self.duration, 0, flags)
        if self.from_current:
            raise ValueError("missing animation duration")
        flags = int(self.loop and self.start != self.end) | (int(self.realtime) << 1)
        return pack("<I4fI", slots[self.target], self.start, self.end,
                    abs(self.scale) or 1., self.blend, flags)


def animation_task(args, targets):
    """GH1 anim_task takes duration first. animate_to starts at the live frame."""
    current = args[0] == (5, "animate_to")
    if (len(args) != (5 if current else 6) or args[2][0] != 5 or
            (current and args[1] != (5, "arena")) or
            any(k not in (0, 1) or not isfinite(v) for k, v in args[3:])):
        raise ValueError("invalid animation task arguments")
    names = targets.get(args[2][1].encode("latin-1"))
    if not names:
        raise ValueError("unresolved animation task target")
    if current:
        start, end, duration = 0., args[3][1], args[4][1]
    else:
        duration, start, end = (v for _, v in args[3:])
    if duration < 0:
        raise ValueError("negative animation duration")
    return tuple(Switch(name, start, end, realtime=args[0] == (5, "game"),
                        duration=duration, from_current=current) for name in names)


def animation_switches(command, targets, *, hold=False):
    """Compile a literal GH1 arena command from the installer's typed DTB nodes."""
    kind, args = command
    if (kind != 0x11 or len(args) < 4 or args[0] not in ((5, "arena"), (5, "game")) or
            args[1] not in ((5, "switch_anim"), (5, "switch_anim_rt")) or args[2][0] != 5):
        raise ValueError("expected literal arena animation switch")
    names = targets.get(args[2][1].encode("latin-1"))
    if not names:
        raise ValueError("unresolved animation target")
    options = {}
    for tag, body in args[3:]:
        if tag != 0x10 or not body or body[0][0] != 5:
            raise ValueError("invalid animation option")
        key = body[0][1]
        size = {"loop": 2, "range": 2, "scale": 1, "blend": 1}.get(key)
        if (key in options or size != len(body) - 1 or
                any(k not in (0, 1) or not isfinite(v) for k, v in body[1:])):
            raise ValueError(f"unsupported animation option {key}")
        options[key] = tuple(v for _, v in body[1:])
    if "loop" not in options and "range" not in options:
        raise ValueError("missing animation range")
    start, end = options.get("loop", options.get("range"))
    return tuple(Switch(name, start, start if hold else end, "loop" in options,
                        args[1][1] == "switch_anim_rt", options.get("scale", (1,))[0],
                        options.get("blend", (0,))[0]) for name in names)


@dataclass(frozen=True)
class Change:
    camera: CameraBox | None = None
    lights: tuple | None = None
    fade: int = 0  # lighting transition duration in 48 kHz samples
    visibility: tuple = ()  # (motion node name, -1 inherit / 0 hide / 1 show)
    animations: tuple[Switch, ...] = ()


@dataclass(frozen=True)
class Trigger:
    track: str
    event: str | int  # exact MIDI text or note-on pitch
    steps: tuple[Change, ...]  # successive triggers cycle through these steps
    parallel: tuple[Change, ...] = ()  # independently cycling script on the same event

    def key(self):
        if not self.track or not self.steps:
            raise ValueError("empty venue trigger")
        if type(self.event) is int and 0 <= self.event <= 127:
            return self.track.encode("ascii"), 1, bytes([self.event])
        if isinstance(self.event, str) and self.event:
            return self.track.encode("ascii"), 0, self.event.encode("ascii")
        raise ValueError("expected MIDI text or note pitch")


def venue_script(read, name, defines=()):
    if not name or name in (".", "..") or any(c in name for c in "/\\:"):
        raise ValueError("invalid venue name")
    return Config(read, defines, typed=True).load(f"venues/{name}/{name}.dta")


# gh1_stage retains the original triggers as well as these time-adjusted
# events. Only the latter carry the venue's required lead times.
GH1_EVENTS = {
    ("BAND DRUMS", 36): "kick_drum",
    ("BAND BASS", 36): "bass_hit",
    ("GH1 UPCOMING", 60): "upcoming_drum_on",
    ("GH1 UPCOMING", 61): "upcoming_drum_off",
    ("EVENTS", "[music_start]"): "music_start",
    ("EVENTS", "[verse]"): "verse",
    ("EVENTS", "[chorus]"): "chorus",
    ("EVENTS", "[solo]"): "solo",
}


def venue_triggers(script, bindings, targets, *, players=None, nodes=None):
    """Bind (track, MIDI event) to a sequence of GH1 handler names.

    Expand only reachable static calls. Dynamic commands must be handled
    explicitly before the installer can publish the venue.
    """
    functions, handlers = {}, {}
    for kind, args in script:
        if kind != 0x11 or len(args) < 2:
            continue
        if args[0] == (5, "func"):
            if args[1][0] != 5 or args[1][1] in functions:
                raise ValueError("invalid or duplicate venue function")
            functions[args[1][1]] = args[2:]
        elif args[0] == (5, "arena") and args[1] == (5, "add_handlers"):
            for tag, body in args[2:]:
                if tag != 0x10 or not body or body[0][0] != 5 or body[0][1] in handlers:
                    raise ValueError("invalid or duplicate venue handler")
                handlers[body[0][1]] = body[1:]

    def resolve(node, variables):
        kind, value = node
        if kind == 2:
            if value not in variables:
                raise ValueError(f"unbound venue variable {value}")
            return variables[value]
        if kind == 0x10:
            return kind, [resolve(child, variables) for child in value]
        return node

    def condition(node, variables):
        kind, value = resolve(node, variables)
        if kind in (0, 1):
            return bool(value)
        if kind == 0x11 and value:
            if tuple(value) == ((5, "game"), (5, "multiplayer")) and players in (1, 2):
                return players == 2
            if value[0] == (5, "!") and len(value) == 2:
                return not condition(value[1], variables)
        raise ValueError("dynamic venue condition")

    def expand(name, values, stack):
        if name in stack or len(stack) >= 64:
            raise ValueError(f"recursive venue call {name}")
        variables = {}
        if name in functions:
            body = functions[name]
            params = ()
            if body and body[0][0] == 0x10:
                params, body = body[0][1], body[1:]
            if len(params) != len(values):
                raise ValueError(f"invalid venue arguments for {name}")
            for (kind, key), value in zip(params, values):
                if kind != 2 or key in variables or value[0] not in (0, 1, 5, 0x12):
                    raise ValueError(f"unsupported venue argument for {name}")
                variables[key] = value
        elif name in handlers and not values:
            body = handlers[name]
        else:
            raise ValueError(f"unresolved venue call {name}")
        yield from statements(body, variables, stack + (name,))

    def statements(body, variables, stack):
        name = stack[-1]
        for tag, cmd in body:
            if tag != 0x11 or not cmd:
                raise ValueError(f"unsupported venue statement in {name}")
            if cmd[0] == (5, "do"):
                yield from statements(cmd[1:], variables, stack)
                continue
            if cmd[0] in ((5, "if"), (5, "unless"), (5, "if_else")):
                if len(cmd) < 3 or (cmd[0][1] == "if_else" and len(cmd) != 4):
                    raise ValueError(f"invalid conditional in {name}")
                take = condition(cmd[1], variables)
                if cmd[0][1] == "if_else":
                    branch = (cmd[2] if take else cmd[3],)
                else:
                    branch = cmd[2:] if take != (cmd[0][1] == "unless") else ()
                yield from statements(branch, variables, stack)
                continue
            args = [resolve(node, variables) for node in cmd]
            if args[0][0] != 5:
                raise ValueError(f"dynamic venue command in {name}")
            if args[0] == (5, "animate_to") or (args[0] in ((5, "arena"), (5, "game"))
                                                and len(args) >= 2 and args[1] == (5, "anim_task")):
                yield from animation_task(args, targets)
                continue
            if len(args) == 3 and args[1] == (5, "set_showing"):
                target = args[0][1].removeprefix("arena::").encode("latin-1")
                if nodes is None or target not in nodes:
                    raise ValueError(f"unresolved visibility target {target!r}")
                yield target, int(condition(args[2], variables))
                continue
            if args[0] in ((5, "arena"), (5, "game")):
                if len(args) < 2 or args[1][0] != 5:
                    raise ValueError(f"invalid venue command in {name}")
                if args[1][1] in ("switch_anim", "switch_anim_rt"):
                    yield from animation_switches((tag, args), targets)
                    continue
                if args[0] == (5, "game"):
                    raise ValueError(f"unsupported game command in {name}")
                args = args[1:]
            yield from expand(args[0][1], args[1:], stack)

    triggers = []
    automatic = bindings is None
    if automatic:
        bindings = {key: name for key, name in GH1_EVENTS.items() if name in handlers}
    for (track, event), sequence in bindings.items():
        if isinstance(sequence, str):
            sequence = (sequence,)
        steps = []
        for name in sequence:
            actions = tuple(expand(name, (), ()))
            if not actions:
                if automatic:
                    continue
                raise ValueError(f"empty animation handler {name}")
            steps.append(Change(animations=tuple(a for a in actions if isinstance(a, Switch)),
                                visibility=tuple(a for a in actions if not isinstance(a, Switch))))
        if automatic and not steps:
            continue
        trigger = Trigger(track, event, tuple(steps))
        trigger.key()
        triggers.append(trigger)
    return tuple(triggers)


def combine_triggers(authored, scripted):
    """Advance camera and script cycles together on their shared MIDI event."""
    result = {}
    for trigger in authored:
        key = trigger.key()
        if key in result:
            raise ValueError("duplicate venue trigger")
        result[key] = trigger
    for trigger in scripted:
        key = trigger.key()
        if key not in result:
            result[key] = trigger
            continue
        if result[key].parallel or trigger.parallel:
            raise ValueError("duplicate parallel trigger")
        result[key] = replace(result[key], parallel=trigger.steps)
    return tuple(result.values())


def cue_ids(scenes):
    keys = {trigger.key() for scene in scenes for trigger in scene.triggers}
    return {key: i for i, key in enumerate(sorted(keys))}


def index_chart(data, ids):
    # The catalog has already checked the GXC1 event and payload bounds.
    tag, division, tracks, rate, count, size, reserved = HEADER.unpack_from(data)
    if tag != b"GXC1" or reserved:
        raise ValueError("expected unindexed chart")
    start = HEADER.size + count * EVENT.size
    events = memoryview(data)[HEADER.size:start]

    def text(offset):
        length, = unpack_from("<I", data, start + offset)
        return data[start + offset + 4:start + offset + 4 + length].rstrip(b"\0")

    names = {track: text(value) for _, _, track, status, meta, value in EVENT.iter_unpack(events)
             if status == 255 and meta == 3}
    timeline = bytearray()
    for index, (_, _, track, status, meta, value) in enumerate(EVENT.iter_unpack(events)):
        if status == 255 and meta == 1:
            key = names.get(track), 0, text(value)
        elif status >> 4 == 9 and value >> 8:
            key = names.get(track), 1, bytes([value & 127])
        else:
            continue
        if key in ids:
            timeline.extend(pack("<II", index, ids[key]))
    header = HEADER.pack(b"GXC3", division, tracks, rate, count, size, len(timeline) // 8)
    return header + timeline + data[HEADER.size:]


def bank(triggers, nodes, ids, drivers=None, tracks=0):
    drivers = drivers or {}
    slots = {name: i for i, name in enumerate(drivers)}
    switches = bytearray()
    groups = [(0, 0)] * (2 * len(ids))
    steps, overrides = bytearray(), bytearray()
    for trigger in triggers:
        i = 2 * ids[trigger.key()]
        if groups[i][1]:
            raise ValueError("duplicate venue trigger")
        groups[i] = (len(steps) // 192, len(trigger.steps))
        if trigger.parallel:
            groups[i+1] = (groups[i][0] + len(trigger.steps), len(trigger.parallel))
        for step in trigger.steps + trigger.parallel:
            flags = int(step.camera is not None) | (int(step.lights is not None) << 1)
            if not flags and not step.visibility and not step.animations:
                raise ValueError("empty stage change")
            if not 0 <= step.fade <= 0xffffffff or (step.fade and step.lights is None):
                raise ValueError("invalid lighting duration")
            steps.extend(pack("<4I", flags, step.fade, len(overrides) // 8, len(step.visibility)))
            steps.extend(step.camera.encode(nodes) if step.camera else bytes(40))
            if step.lights is None:
                steps.extend(bytes(128))
            else:
                if len(step.lights) != 8 or any(len(v) != 4 or not all(map(isfinite, v))
                                                for v in step.lights):
                    raise ValueError("invalid cue lighting")
                steps.extend(pack("<32f", *(n for v in step.lights for n in v)))
            steps.extend(pack("<II", len(switches) // 24, len(step.animations)))
            for action in step.animations:
                switches.extend(action.encode(slots))
            for node, showing in step.visibility:
                if node not in nodes or showing not in (-1, 0, 1):
                    raise ValueError("invalid visibility target")
                overrides.extend(pack("<Ii", nodes[node], showing))
    raw = bytearray(pack("<4s7I", b"GXQ4", 0, 0, len(ids), len(steps) // 192,
                         len(overrides) // 8, len(switches) // 24, len(slots)))
    for first, count in groups:
        raw.extend(pack("<III", first, count, 0))
    raw.extend(steps)
    raw.extend(overrides)
    raw.extend(switches)
    for first, count, *filters in drivers.values():
        if first < 0 or count <= 0 or first + count > tracks:
            raise ValueError("invalid animation track span")
        if len(filters) > 1:
            raise ValueError("invalid driver filter count")
        raw.extend(pack("<II56x", first, count))
        raw.extend((filters[0] if filters else FrameFilter()).encode())
    pack_into("<I", raw, 4, len(raw))
    pack_into("<I", raw, 8, crc32(raw))
    return bytes(raw)
