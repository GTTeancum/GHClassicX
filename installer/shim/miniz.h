#pragma once
// The one miniz call src/milo/milo.cpp makes, by zlib.
#include <zlib.h>

#include <cstddef>

constexpr size_t TINFL_DECOMPRESS_MEM_TO_MEM_FAILED = static_cast<size_t>(-1);
enum { TINFL_FLAG_PARSE_ZLIB_HEADER = 1 };

inline size_t tinfl_decompress_mem_to_mem(void *out, size_t outSize, const void *in, size_t inSize, int flags)
{
    z_stream z{};
    if (inflateInit2(&z, flags & TINFL_FLAG_PARSE_ZLIB_HEADER ? 15 : -15) != Z_OK)
        return TINFL_DECOMPRESS_MEM_TO_MEM_FAILED;
    z.next_in = static_cast<Bytef *>(const_cast<void *>(in));
    z.avail_in = static_cast<uInt>(inSize);
    z.next_out = static_cast<Bytef *>(out);
    z.avail_out = static_cast<uInt>(outSize);
    const int end = inflate(&z, Z_FINISH);
    const size_t got = z.total_out;
    inflateEnd(&z);
    return end == Z_STREAM_END ? got : TINFL_DECOMPRESS_MEM_TO_MEM_FAILED;
}
