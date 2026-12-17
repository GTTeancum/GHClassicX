"""In-memory installer checks using synthetic PS-ADPCM blocks."""

from io import BytesIO
from struct import pack, unpack_from
from unittest import TestCase, main
from zlib import crc32

from xbox_audio import HEADER
from xbox_vgs import Route, decode, write_vgs


def block(tag, pair, control=12):
    return bytes([control, tag]) + bytes([pair]) * 14


class VgsTest(TestCase):
    header = pack("<4s7I", b"VgS!", 2, 48000, 2, 48000, 2, 24000, 1).ljust(128, b"\0")
    source = (header + block(0, 0x87) + block(1, 0x12) + block(130, 0x33)
              + block(128, 0, 0x1c) + block(129, 0))
    routes = [Route(0, 1, 0), Route(1, 0, 1), Route(2, 1, 1)]

    def test_history(self):
        _, pcm = decode(BytesIO(self.source))[0]
        self.assertEqual(list(pcm[:2]), [7, -8])
        self.assertEqual(pcm[28], -7)

    def test_invalid(self):
        for data in (self.source[:-1], self.header + block(3, 0) + self.source[144:],
                     self.header + block(128, 0) + self.source[144:], bytes(128)):
            with self.assertRaises(ValueError):
                decode(BytesIO(data))
        with self.assertRaises(ValueError):
            write_vgs(BytesIO(), 123, BytesIO(self.source), self.routes[:2])

    def test_pack(self):
        for delay in (0, -1, 8191):
            out = BytesIO()
            length = write_vgs(out, 123, BytesIO(self.source), self.routes, delay)
            data = out.getvalue()
            tag, index, rate, stride, frames, voices, blocks, crc, key = HEADER.unpack_from(data)
            self.assertEqual((tag, rate, frames, voices, key), (b"GXA1", 48000, 56 + delay, 3, 123))
            self.assertEqual(length, len(data))
            table = bytearray(data[:index])
            table[28:32] = bytes(4)
            self.assertEqual(crc32(table), crc)
            for i in range(blocks):
                start = index + i * stride * 12
                expected, = unpack_from("<I", data, HEADER.size + 4 * i)
                self.assertEqual(crc32(data[start:start + stride * 12]), expected)

            def sample(n, voice):
                frame = (n // stride * voices + voice) * stride + n % stride
                return unpack_from("<hh", data, index + 4 * frame)

            self.assertEqual(sample(delay + 1, 0), (-8, 0))
            self.assertEqual(sample(delay + 1, 1), (0, 1))
            self.assertEqual(sample(delay + 24, 2), (3, 3))
            if delay > 0:
                self.assertEqual(sample(delay - 1, 0), (0, 0))


if __name__ == "__main__":
    main()
