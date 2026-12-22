// The toolkit's own versions of these go a byte at a time.
#include <stddef.h>
#include <stdint.h>
typedef float four __attribute__((vector_size(16), aligned(4), may_alias));
typedef uint32_t word __attribute__((aligned(1), may_alias));

void* memcpy(void* restrict to, const void* restrict from, size_t n) {
    unsigned char* d = to;
    const unsigned char* s = from;
    if (n >= 512) {
        const size_t lead = -(uintptr_t)d & 15;
        *(four*)d = *(const four*)s;
        d += lead; s += lead; n -= lead;
        size_t words = n >> 2;
        __asm__ volatile("rep movsl" : "+D"(d), "+S"(s), "+c"(words) : : "memory");
        n &= 3;
    } else {
        for (; n >= 32; n -= 32, d += 32, s += 32) {
            const four a = ((const four*)s)[0], b = ((const four*)s)[1];
            ((four*)d)[0] = a;
            ((four*)d)[1] = b;
        }
        if (n >= 16) { *(four*)d = *(const four*)s; d += 16; s += 16; n -= 16; }
        for (; n >= 4; n -= 4, d += 4, s += 4) *(word*)d = *(const word*)s;
    }
    while (n--) *d++ = *s++;
    return to;
}
void* memset(void* to, int value, size_t n) {
    unsigned char* d = to;
    const uint32_t v = (value & 255) * 0x01010101u;
    if (n >= 64) {
        while ((uintptr_t)d & 3) { *d++ = (unsigned char)value; --n; }
        size_t words = n >> 2;
        __asm__ volatile("rep stosl" : "+D"(d), "+c"(words) : "a"(v) : "memory");
        n &= 3;
    } else for (; n >= 4; n -= 4, d += 4) *(word*)d = v;
    while (n--) *d++ = (unsigned char)value;
    return to;
}
int memcmp(const void* a, const void* b, size_t n) {
    const unsigned char *x = a, *y = b;
    for (; n >= 4 && *(const word*)x == *(const word*)y; n -= 4, x += 4, y += 4) {}
    for (; n--; ++x, ++y) if (*x != *y) return *x - *y;
    return 0;
}
