"""Compile PS2 VGS channels into the stereo planes consumed by Xbox Stems."""

from array import array
from dataclasses import dataclass
from io import BytesIO
from math import gcd, isfinite
from struct import iter_unpack, unpack_from
from typing import BinaryIO

import numpy as np
from scipy.signal import resample_poly

from xbox_audio import Stem, write_song


@dataclass(frozen=True)
class Route:
    """Linear left/right mix coefficients after applying authored volume and pan."""
    voice: int  # backing, lead, second
    left: float
    right: float


FILTERS = ((0, 0), (60, 0), (115, -52), (98, -55), (122, -60))
NIBBLES = tuple(tuple(((n ^ 8) - 8) << (12 - shift) for n in range(16))
                for shift in range(13))


def decode(source: BinaryIO):
    header = source.read(128)
    if len(header) != 128 or header[:8] != b"VgS!\x02\0\0\0":
        raise ValueError("expected a VGS version 2 stream")
    channels = []
    for slot, (rate, blocks) in enumerate(iter_unpack("<II", header[8:])):
        if not rate and not blocks:
            continue
        if slot != len(channels) or not 4000 <= rate <= 96000 or not blocks:
            raise ValueError("invalid VGS channel descriptor")
        channels.append((rate, blocks))
    if not channels:
        raise ValueError("empty VGS")
    remaining = [blocks for _, blocks in channels]
    history = [(0, 0)] * len(channels)
    samples = [array("h") for _ in channels]
    # Channels at lower rates skip rounds. Dispatch by tag, retaining separate
    # predictor state across both interleaving and input buffer boundaries.
    total = sum(remaining)
    while total:
        count = min(total, 4096)
        chunk = source.read(count * 16)
        if len(chunk) != count * 16:
            raise ValueError("short VGS block read")
        total -= count
        for ctrl, tag, packed in iter_unpack("<BB14s", chunk):
            c = tag & 15
            if c >= len(channels) or not remaining[c]:
                raise ValueError("unexpected VGS channel")
            remaining[c] -= 1
            if tag & 128 and remaining[c]:
                raise ValueError("premature VGS channel end")
            # Match src/synth/adpcm.h including reserved shifts and rounding.
            shift = ctrl & 15
            steps = NIBBLES[shift if shift <= 12 else 9]
            a, b = FILTERS[min(ctrl >> 4, 4)]
            x, y = history[c]
            append = samples[c].append
            for byte in packed:
                for delta in (steps[byte & 15], steps[byte >> 4]):
                    value = delta + ((x * a + y * b + 32) >> 6)
                    y, x = x, max(-32768, min(32767, value))
                    append(x)
            history[c] = x, y
    return [(rate, pcm) for (rate, _), pcm in zip(channels, samples)]


def write_vgs(out: BinaryIO, song_id: int, source: BinaryIO,
              routes: list[Route], delay: int = 0) -> int:
    """Consume one VGS extent. Delay is signed and measured at 48 kHz."""
    return mix_song(out, song_id, decode(source), routes, delay)


def write_mogg(out: BinaryIO, song_id: int, data: bytes,
               routes: list[Route], delay: int = 0) -> int:
    """GH2 Xbox 360 version 10 MOGG. Keep Vorbis channels in file order."""
    import soundfile as sf

    if len(data) < 8:
        raise ValueError("short MOGG header")
    version, start = unpack_from("<II", data)
    if version != 10 or start < 8 or data[start:start + 4] != b"OggS":
        raise ValueError("expected unencrypted GH2 MOGG")
    with sf.SoundFile(BytesIO(data[start:])) as stream:
        if (stream.format != "OGG" or stream.subtype != "VORBIS" or
                stream.channels != len(routes) or not 4000 <= stream.samplerate <= 96000):
            raise ValueError("incompatible MOGG recording")
        pcm = stream.read(dtype="float32", always_2d=True)
        if not len(pcm) or len(pcm) != stream.frames or not np.isfinite(pcm).all():
            raise ValueError("invalid Vorbis samples")
        pcm *= 32768
        channels = [(stream.samplerate, col) for col in pcm.T]
    return mix_song(out, song_id, channels, routes, delay)


def mix_song(out, song_id, channels, routes, delay):
    voices = {r.voice for r in routes}
    if voices not in ({0, 1}, {0, 1, 2}) or any(
            not isfinite(v) for r in routes for v in (r.left, r.right)):
        raise ValueError("invalid stem routing")
    if len(channels) != len(routes):
        raise ValueError("recording channel count differs from routing")
    stems = []
    for voice in range(len(voices)):
        group = [(route, rate, pcm) for route, (rate, pcm) in zip(routes, channels)
                 if route.voice == voice]
        frames = max((len(pcm) * 48000 + rate - 1) // rate for _, rate, pcm in group)
        mix = np.zeros((frames, 2), dtype=np.float32)
        for route, rate, pcm in group:
            signal = np.asarray(pcm, dtype=np.float32)
            if rate != 48000:
                divisor = gcd(rate, 48000)
                signal = resample_poly(signal, 48000 // divisor, rate // divisor,
                                       window=("kaiser", 8.6))
            mix[:len(signal), 0] += signal * route.left
            mix[:len(signal), 1] += signal * route.right
        np.rint(mix, out=mix)
        np.clip(mix, -32768, 32767, out=mix)
        stems.append(Stem(BytesIO(mix.astype("<i2").tobytes()), frames, delay))
    return write_song(out, song_id, *stems)
