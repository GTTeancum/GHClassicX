"""Resolve venue triggers once, preserving chart order at equal sample times."""

from dataclasses import dataclass, replace
from fractions import Fraction
from math import isfinite
from struct import pack, pack_into, unpack_from
from zlib import crc32

from xbox_charts import HEADER, EVENT
from xbox_dtb import Config
from xbox_highway import CameraBox
from xbox_motion import BeatClock, FrameFilter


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
    track: str | None  # None selects a live hit (0..9) or lighting function (10..16)
    event: str | int  # exact MIDI text or note-on pitch
    steps: tuple[Change, ...]  # successive triggers cycle through these steps
    parallel: tuple[Change, ...] = ()  # independently cycling script on the same event
    delay: Fraction = Fraction(0)  # GH1 ticks, 480 per quarter note
    period: int = 1
    phase: int = 0

    def key(self):
        if not isfinite(self.delay) or self.delay < 0 or not 0 <= self.phase < self.period:
            raise ValueError("invalid venue schedule")
        schedule = (self.delay, self.period, self.phase) if self.delay or self.period != 1 else ()
        if self.track is None:
            if type(self.event) != int or not 0 <= self.event < 17 or not self.steps:
                raise ValueError("invalid live hit trigger")
            return (None, self.event) + schedule
        if not self.track or not self.steps:
            raise ValueError("empty venue trigger")
        if type(self.event) is int and 0 <= self.event <= 127:
            return (self.track.encode("ascii"), 1, bytes([self.event])) + schedule
        if isinstance(self.event, str) and self.event:
            return (self.track.encode("ascii"), 0, self.event.encode("ascii")) + schedule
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

# Order shared with the Xbox lighting state machine in venue_tasks.h.
LIGHT_FUNCTIONS = ("set_lights_bad",) + tuple(
    f"set_lights_{level}_{section}" for level in ("okay", "great")
    for section in ("verse", "chorus", "solo"))
LIGHT_EVENTS = tuple((b"EVENTS", 0, text) for text in
                     (b"[music_start]", b"[verse]", b"[chorus]", b"[solo]"))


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
            if value[0] in ((5, "=="), (5, "!=")) and len(value) == 3:
                a, b = (resolve(arg, variables) for arg in value[1:])
                if a[0] in (0, 1) and b[0] in (0, 1):
                    return (a[1] == b[1]) == (value[0][1] == "==")
        raise ValueError("dynamic venue condition")

    def expand(name, values, stack, delay):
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
        elif name in handlers and name == "hit_gem" and len(values) == 1:
            variables["slot"] = values[0]
            body = handlers[name]
            if body and body[0] == (0x10, [(2, "slot")]):
                body = body[1:]
        elif name in handlers and not values:
            body = handlers[name]
        else:
            raise ValueError(f"unresolved venue call {name}")
        yield from statements(body, variables, stack + (name,), delay)

    def statements(body, variables, stack, delay):
        name = stack[-1]
        for tag, cmd in body:
            if tag != 0x11 or not cmd:
                raise ValueError(f"unsupported venue statement in {name}")
            if cmd[0] == (5, "do"):
                yield from statements(cmd[1:], variables, stack, delay)
                continue
            if cmd[0] == (5, "switch") and len(cmd) >= 3:
                kind, selector = resolve(cmd[1], variables)
                if kind not in (0, 1, 5, 0x12):
                    raise ValueError("dynamic venue switch")
                for tag, arm in cmd[2:]:
                    if tag != 0x10 or not arm:
                        raise ValueError("invalid venue switch arm")
                    key, test = resolve(arm[0], variables)
                    if key not in (0, 1, 5, 0x12):
                        raise ValueError("dynamic venue switch case")
                    if (key, test) == (5, "default") or test == selector:
                        yield from statements(arm[1:], variables, stack, delay)
                        break
                continue
            if cmd[0] in ((5, "if"), (5, "unless"), (5, "if_else")):
                if len(cmd) < 3 or (cmd[0][1] == "if_else" and len(cmd) != 4):
                    raise ValueError(f"invalid conditional in {name}")
                take = condition(cmd[1], variables)
                if cmd[0][1] == "if_else":
                    branch = (cmd[2] if take else cmd[3],)
                else:
                    branch = cmd[2:] if take != (cmd[0][1] == "unless") else ()
                yield from statements(branch, variables, stack, delay)
                continue
            if (len(cmd) >= 2 and cmd[0] in ((5, "arena"), (5, "game")) and
                    cmd[1] == (5, "delay_task")):
                if len(cmd) < 4:
                    raise ValueError("empty delay_task")
                kind, ticks = resolve(cmd[2], variables)
                if kind not in (0, 1) or not isfinite(ticks) or ticks < 0:
                    raise ValueError("invalid delay_task duration")
                yield from statements(cmd[3:], variables, stack, delay + Fraction(ticks))
                continue
            args = [resolve(node, variables) for node in cmd]
            if args[0][0] != 5:
                raise ValueError(f"dynamic venue command in {name}")
            if args[0] == (5, "animate_to") or (args[0] in ((5, "arena"), (5, "game"))
                                                and len(args) >= 2 and args[1] == (5, "anim_task")):
                for action in animation_task(args, targets):
                    yield delay, action
                continue
            if len(args) == 3 and args[1] == (5, "set_showing"):
                target = args[0][1].removeprefix("arena::").encode("latin-1")
                if nodes is None or target not in nodes:
                    raise ValueError(f"unresolved visibility target {target!r}")
                yield delay, (target, int(condition(args[2], variables)))
                continue
            if args[0] in ((5, "arena"), (5, "game")):
                if len(args) < 2 or args[1][0] != 5:
                    raise ValueError(f"invalid venue command in {name}")
                if args[1][1] in ("switch_anim", "switch_anim_rt"):
                    for action in animation_switches((tag, args), targets):
                        yield delay, action
                    continue
                if args[0] == (5, "game"):
                    raise ValueError(f"unsupported game command in {name}")
                args = args[1:]
            yield from expand(args[0][1], args[1:], stack, delay)

    triggers = []
    automatic = bindings is None
    if automatic:
        bindings = {key: name for key, name in GH1_EVENTS.items() if name in handlers}
        for i, name in enumerate(LIGHT_FUNCTIONS):
            if name in functions or name in handlers:
                bindings[None, 10+i] = name
        if "hit_gem" in handlers or "hit_gem" in functions:
            # src/gh1/scripts.dta routes hit_p0_fret1..5 only.
            for i in range(5):
                bindings[None, i] = "hit_gem"
    for (track, event), sequence in bindings.items():
        if isinstance(sequence, str):
            sequence = (sequence,)
        sequence = tuple(sequence)
        if not sequence:
            raise ValueError("empty venue trigger")
        schedules = {}
        for phase, name in enumerate(sequence):
            batches = {}
            if track is None and (type(event) != int or not
                                  (0 <= event < 5*(players or 2) or 10 <= event < 17)):
                raise ValueError("invalid live hit binding")
            values = ((0, event % 5),) if track is None and name == "hit_gem" else ()
            if values and name in functions and (not functions[name] or functions[name][0][0] != 0x10
                                                  or not functions[name][0][1]):
                values = ()
            for delay, action in expand(name, values, (), Fraction(0)):
                batches.setdefault(delay, []).append(action)
            if not batches and not automatic:
                raise ValueError(f"empty animation handler {name}")
            for delay, actions in batches.items():
                step = Change(animations=tuple(a for a in actions if isinstance(a, Switch)),
                              visibility=tuple(a for a in actions if not isinstance(a, Switch)))
                schedules.setdefault(delay, {})[phase] = step
        for delay, phases in schedules.items():
            if len(phases) == len(sequence):
                triggers.append(Trigger(track, event, tuple(phases.values()), delay=delay))
            else:
                # Sparse phases are selected offline for chart events and
                # by the per-fret occurrence counter for judged hits.
                for phase, step in phases.items():
                    triggers.append(Trigger(track, event, (step,), delay=delay,
                                            period=len(sequence), phase=phase))
    for trigger in triggers:
        trigger.key()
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
    keys = set()
    for scene in scenes:
        for trigger in scene.triggers:
            if trigger.track is not None:
                keys.add(trigger.key())
            elif trigger.event >= 10:
                keys.update(LIGHT_EVENTS)
    return {key: i for i, key in enumerate(sorted(keys))}


def index_chart(data, ids, *, extra_bytes=None):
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
    schedules = {}
    for key, group in ids.items():
        if len(key) > 3:
            schedules.setdefault(key[:3], []).append((*key[3:], group))
    occurrences, immediate, pending = {}, {}, []
    last_tick = EVENT.unpack_from(events, (count - 1)*EVENT.size)[1] if count else 0
    if schedules:
        last_tick = next((tick for _, tick, track, status, meta, value in EVENT.iter_unpack(events)
                          if status == 255 and meta == 1 and names.get(track) == b"EVENTS"
                          and text(value) in (b"end", b"[end]")), last_tick)
    # The original event data and lane workspace have already been budgeted.
    # An inserted event adds its own timeline entry and length-prefixed frame.
    remaining = extra_bytes
    if remaining is not None and remaining < 0:
        raise ValueError("chart exceeds gameplay arena")
    for index, (_, tick, track, status, meta, value) in enumerate(EVENT.iter_unpack(events)):
        if status == 255 and meta == 1:
            key = names.get(track), 0, text(value)
        elif status >> 4 == 9 and value >> 8:
            key = names.get(track), 1, bytes([value & 127])
        else:
            continue
        if key in ids:
            immediate[index] = ids[key]
            if remaining is not None:
                remaining -= 8
                if remaining < 0:
                    raise ValueError("venue timeline exceeds gameplay arena")
        if key in schedules:
            occurrence = occurrences.get(key, 0)
            occurrences[key] = occurrence + 1
            for delay, period, phase, group in schedules[key]:
                if occurrence % period != phase:
                    continue
                due = tick + Fraction(delay) * division / 480
                if due <= last_tick:
                    if remaining is not None:
                        remaining -= 8 + EVENT.size + 8
                        if remaining < 0:
                            raise ValueError("delayed venue tasks exceed gameplay arena")
                    pending.append((due, index, group))
    if pending:
        return scheduled_chart(data, events, immediate, pending)
    timeline = bytearray()
    for index, group in immediate.items():
        timeline.extend(pack("<II", index, group))
    header = HEADER.pack(b"GXC3", division, tracks, rate, count, size, len(timeline) // 8)
    return header + timeline + data[HEADER.size:]


def scheduled_chart(data, events, immediate, pending):
    """Merge tasks at their exact musical positions before rounding to samples."""
    clock = BeatClock(data)
    _, division, tracks, rate, count, _, _ = HEADER.unpack_from(data)
    records, timeline = bytearray(), bytearray()
    pool = bytearray(data[HEADER.size + len(events):])
    # Earlier registrations win ties. Zero-delay sparse actions follow
    # their own source event, before subsequent events at that tick.
    pending.sort(key=lambda item: item[:2])
    tasks = iter(pending)
    task = next(tasks, None)
    for index in range(count + 1):
        tick = EVENT.unpack_from(events, index*EVENT.size)[1] if index < count else 1 << 32
        while task and task[:2] < (tick, index):
            due, _, group = task
            timeline.extend(pack("<II", len(records) // EVENT.size, group))
            # Sequencer-specific meta event. Keep fractional positions in
            # GH1 frame units even when the song uses a different PPQ.
            records.extend(EVENT.pack(clock.sample(due), int(due), 0, 255, 127, len(pool)))
            pool.extend(pack("<If", 4, float(due * 480 / division)))
            task = next(tasks, None)
        if index == count:
            break
        if index in immediate:
            timeline.extend(pack("<II", len(records) // EVENT.size, immediate[index]))
        records.extend(events[index*EVENT.size:(index+1)*EVENT.size])
    if task:
        raise ValueError("unmerged venue task")
    header = HEADER.pack(b"GXC3", division, tracks, rate, count + len(pending),
                         len(pool), len(timeline) // 8)
    return header + timeline + records + pool


def bank(triggers, nodes, ids, drivers=None, tracks=0, *, hit_capacity=0,
         excitement=None, players=1):
    drivers = drivers or {}
    slots = {name: i for i, name in enumerate(drivers)}
    switches = bytearray()
    triggers = tuple(triggers)
    live = any(t.track is None for t in triggers)
    lighting = any(t.track is None and t.event >= 10 for t in triggers)
    channels = 17 if lighting else 10 if live else 0
    routes = sorted({t.key() for t in triggers if t.track is None and (t.delay or t.period != 1)})
    route_ids = {key: len(ids) + channels + i for i, key in enumerate(routes)}
    if lighting:
        if (not excitement or len(excitement) != 2 or not all(map(isfinite, excitement))
                or not excitement[0] < excitement[1] or players not in (1, 2)):
            raise ValueError("expected authored okay and great crowd thresholds")
        okay, great = unpack_from("<2f", pack("<2f", *excitement))
        if not okay < great:
            raise ValueError("indistinguishable Xbox crowd thresholds")
        if not any(key[1] < 10 for key in routes):
            hit_capacity = 0
        # At most one change per four beats, plus intro, music start and win.
        delays = [key[2] for key in routes if key[1] >= 10]
        if delays:
            hit_capacity += 4 + int(max(delays) // 1920)
    if routes and (not 0 < hit_capacity <= 65535 or len(routes) > 65535):
        raise ValueError("invalid live hit queue capacity")
    groups = [(0, 0)] * (2 * (len(ids) + channels + len(routes)))
    steps, overrides = bytearray(), bytearray()
    for trigger in triggers:
        key = trigger.key()
        if trigger.track is None:
            i = 2 * route_ids.get(key, len(ids) + trigger.event)
        else:
            i = 2 * ids[key]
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
    tag = b"GXQ7" if lighting else b"GXQ6" if routes else b"GXQ5" if live else b"GXQ4"
    raw = bytearray(pack("<4s7I", tag, 0, 0, len(ids), len(steps) // 192,
                         len(overrides) // 8, len(switches) // 24, len(slots)))
    if routes or lighting:
        raw.extend(pack("<II", len(routes), hit_capacity))
        if lighting:
            raw.extend(pack("<4I2fI", *(ids[key] for key in LIGHT_EVENTS), *excitement, players))
        for _, fret, delay, period, phase in routes:
            raw.extend(pack("<IfII", fret, delay, period, phase))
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
