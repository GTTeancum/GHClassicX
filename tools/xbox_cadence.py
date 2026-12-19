"""Read GHClassicX.log offline and print interval reports to stdout."""

import json
from dataclasses import dataclass, field
from math import ceil
from pathlib import Path
from statistics import mean, median


@dataclass(frozen=True)
class Frame:
    blank: int
    tick: int
    frame: int
    address: int
    phase: int
    mode: int
    players: int
    epoch: int
    sample: int
    poll: int
    audio: int
    periods: int
    skipped: int
    repeated: int
    start: int
    acquired: int
    simulated: int
    submitted: int
    completed: int
    wraps: int
    empty_polls: int
    hidden: int
    culled: int
    draws: int
    triangles: int
    uploads: int | None = None
    evictions: int | None = None


@dataclass
class Run:
    build: str
    scenario: str
    start: int
    video: tuple = ()
    frames: list = field(default_factory=list)
    memory: list = field(default_factory=list)
    errors: list = field(default_factory=list)
    closed: bool = False


def runs(lines):
    current = None
    for number, line in enumerate(lines, 1):
        fields = line.split()
        if not fields:
            continue
        tag, *args = fields
        if tag == "GXR":
            if current:
                yield current
            version, build, scenario, start = args
            if version != "1":
                raise ValueError(f"unknown trace version on line {number}")
            current = Run(build, scenario, int(start))
        elif current:
            if tag == "GXV":
                if current.video or len(args) != 16:
                    raise ValueError(f"invalid video header on line {number}")
                current.video = tuple(map(int, args))
            elif tag == "GXF":
                if len(args) not in (25, 27):
                    raise ValueError(f"invalid frame on line {number}")
                current.frames.append(Frame(*map(int, args)))
            elif tag == "GXM":
                scene, free, peak, mesh, textures, motion, gameplay, scratch = map(int, args)
                current.memory.append(dict(scene=scene, available_bytes=4096*free,
                                           sampled_system_peak_bytes=4096*peak, geometry_bytes=mesh,
                                           texture_bytes=textures, motion_bytes=motion,
                                           gameplay_bytes=gameplay, scratch_reserved_bytes=scratch))
            elif tag == "GXE":
                current.errors.append(" ".join(args))
            elif tag == "GXZ":
                current.closed = args == ["1"]
                yield current
                current = None
    if current:
        yield current


def summary(values):
    if not values:
        return None
    v = sorted(values)
    return dict(mean=mean(v), minimum=v[0], median=median(v), maximum=v[-1],
                p95=v[ceil(.95 * len(v)) - 1], p99=v[ceil(.99 * len(v)) - 1])


def segment(frames, hz, frequency):
    # Count periods between distinct frames. IRQ timestamp jitter affects
    # the measured duration, never the count of observed repeated refreshes.
    scale = 1000 / frequency
    distinct, misses, errors, intervals = [], [], [], []
    previous = None
    for f in frames:
        if not (f.start <= f.acquired <= f.simulated <= f.submitted <= f.completed <= f.tick):
            errors.append((f.blank, "invalid CPU/GPU timeline"))
        if not f.draws or not f.triangles:
            errors.append((f.blank, "empty gameplay submission"))
        if previous:
            last = distinct[-1]
            repeat = f.frame == previous.frame or (f.epoch == last.epoch and f.sample <= last.sample)
            periods = (f.blank - last.blank) & 0xffffffff
            if (repeat != bool(f.repeated) or periods != f.periods or
                    f.skipped != max(0, f.frame - previous.frame - 1)):
                errors.append((f.blank, "inconsistent cadence counters"))
            if f.frame != previous.frame and f.address == previous.address:
                errors.append((f.blank, "new frame on active buffer"))
            if f.frame < previous.frame or (f.frame == previous.frame and f.address != previous.address):
                errors.append((f.blank, "invalid frame identity"))
            if repeat:
                misses.append(dict(blank=f.blank, frame=f.frame, since_frame=last.frame,
                                   periods=periods, elapsed_ms=(f.tick - last.tick) * scale))
            else:
                intervals.append((periods, (f.tick - last.tick) * scale))
        else:
            repeat = False
        if not repeat:
            distinct.append(f)
        previous = f
    durations = sorted((ms for _, ms in intervals), reverse=True)
    def low(fraction):
        if not durations:
            return None
        return 1000 / mean(durations[:ceil(fraction * len(durations))])
    def cost(a, b):
        return summary([(getattr(f, b) - getattr(f, a)) * scale for f in distinct])
    skipped = sum(f.skipped for f in frames)
    return dict(mode=frames[0].mode, players=frames[0].players, first_blank=frames[0].blank,
                last_blank=frames[-1].blank, distinct=len(distinct), repeated=len(misses),
                skipped=skipped, missed_refreshes=misses, errors=errors,
                intervals_over_one_refresh=sum(n > 1 for n, _ in intervals),
                longest_periods=max((n for n, _ in intervals), default=0),
                interval_ms=summary(durations), average_fps=1000 / mean(durations) if durations else None,
                low_1_percent=low(.01), low_0_1_percent=low(.001),
                gpu_wait_ms=cost("start", "acquired"), simulation_ms=cost("acquired", "simulated"),
                submission_ms=cost("simulated", "submitted"), completion_ms=cost("submitted", "completed"),
                draws=summary([f.draws for f in distinct]), triangles=summary([f.triangles for f in distinct]),
                shader_uploads=summary([f.uploads for f in distinct if f.uploads is not None]),
                shader_overlap_evictions=summary([f.evictions for f in distinct if f.evictions is not None]),
                buffer_wraps=sum(f.wraps for f in distinct), max_empty_polls=max(f.empty_polls for f in frames),
                cadence_failure=bool(misses or skipped or errors or not intervals or not hz))


def report(run):
    errors = list(run.errors)
    if not run.closed:
        errors.append("incomplete or failed run")
    if not run.video or not run.video[-1]:
        return dict(build=run.build, scenario=run.scenario, errors=errors + ["missing video timing"],
                    cadence_failure=True)
    w, h, pitch, bpp, nominal, encoder, cols, rows, stride, pixel, dp, db, cb, cf, df, freq = run.video
    if ((w, h) not in ((640, 480), (1280, 720)) or (cols, rows) != (w, h) or
            bpp != 32 or pixel & 3 != 3 or pitch != 4 * w or stride != pitch or
            dp != pitch or db != dp * h or cb != pitch * h or nominal != 60):
        errors.append("display layout mismatch")
    frames = run.frames
    for a, b in zip(frames, frames[1:]):
        delta = (b.tick - a.tick) * nominal / freq
        if ((b.blank - a.blank) & 0xffffffff) != 1 or not .5 < delta < 1.5:
            errors.append(f"unreliable blank timing at {b.blank}")
    elapsed = frames[-1].tick - frames[0].tick if frames else 0
    hz = (len(frames) - 1) * freq / elapsed if elapsed > 0 else None
    if not hz or not 59 <= hz <= 61:
        errors.append("nominal 60 Hz operation unconfirmed")
    groups, playing = [], []
    for frame in frames:
        if playing and (frame.phase != 1 or (playing[0].mode, playing[0].players) != (frame.mode, frame.players)):
            groups.append(segment(playing, hz, freq))
            playing = []
        if frame.phase == 1:
            playing.append(frame)
    if playing:
        groups.append(segment(playing, hz, freq))
    if not groups:
        errors.append("no gameplay intervals")
    return dict(build=run.build, scenario=run.scenario, resolution=[w, h], encoder=encoder,
                color_format=cf, depth_format=df, measured_hz=hz, budget_ms=1000 / hz if hz else None,
                errors=errors, segments=groups, memory=run.memory,
                cadence_failure=bool(errors or any(s["cadence_failure"] for s in groups)))


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    with args.log.open(encoding="utf-8", errors="replace") as log:
        for item in runs(log):
            print(json.dumps(report(item)))
