"""GXA1 song pack writer for decoded 48 kHz signed stereo PCM (little endian)."""

from dataclasses import dataclass
import struct
from typing import BinaryIO
from zlib import crc32


FRAMES = 8192
ALIGN = 4096
HEADER = struct.Struct("<4s7IQ")


@dataclass(frozen=True)
class Stem:
    pcm: BinaryIO
    frames: int
    delay: int = 0  # signed frames relative to chart zero

    def block(self, start: int) -> bytes:
        result = bytearray(FRAMES * 4)
        first = max(start, self.delay)
        end = min(start + FRAMES, self.delay + self.frames)
        if end > first:
            self.pcm.seek((first - self.delay) * 4)
            size = (end - first) * 4
            data = self.pcm.read(size)
            if len(data) != size:
                raise ValueError("truncated stereo stem")
            offset = (first - start) * 4
            result[offset:offset + size] = data
        return bytes(result)


def write_song(out: BinaryIO, song_id: int, backing: Stem, guitar: Stem,
               second: Stem | None = None) -> int:
    """Write one aligned extent. Input stems already include authored pan/gain.

    Slot 1 carries lead or co-op lead, slot 2 rhythm or bass. A different
    recording for co-op uses a separate extent. Preserve each voice as a
    contiguous stereo plane within every seek block.
    """
    origin = out.tell()
    stems = (backing, guitar) if second is None else (backing, guitar, second)
    if origin % ALIGN or not 0 < song_id < 1 << 64:
        raise ValueError("invalid song location or ID")
    if any(s.frames <= 0 or s.frames + s.delay <= 0 for s in stems):
        raise ValueError("empty stem after trimming")
    frames = max(s.frames + s.delay for s in stems)
    blocks = (frames + FRAMES - 1) // FRAMES
    index_size = (HEADER.size + 4 * blocks + ALIGN - 1) // ALIGN * ALIGN
    length = index_size + blocks * FRAMES * 4 * len(stems)
    if origin + length > 0x7fffffff or index_size > 131072:
        raise ValueError("audio extent exceeds pack limits")
    index = bytearray(index_size)
    HEADER.pack_into(index, 0, b"GXA1", index_size, 48000, FRAMES, frames,
                     len(stems), blocks, 0, song_id)
    out.seek(origin + index_size)
    for block in range(blocks):
        checksum = 0
        for stem in stems:
            plane = stem.block(block * FRAMES)
            checksum = crc32(plane, checksum)
            if out.write(plane) != len(plane):
                raise OSError("short audio write")
        struct.pack_into("<I", index, HEADER.size + 4 * block, checksum)
    struct.pack_into("<I", index, 28, crc32(index))
    out.seek(origin)
    if out.write(index) != index_size:
        raise OSError("short audio index write")
    out.seek(origin + length)
    return length
