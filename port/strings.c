// The C library's text and memory routines, which GH2 had in PS2 vector code.
#include "ps2.h"

#define A0 ((u32)R.r[4])
#define A1 ((u32)R.r[5])
#define A2 ((u32)R.r[6])
#define GIVE(v) (R.r[2] = (s32)(v))
#define TEXT(a) ((char*)AT(a))

// GH2 gets the difference between the bytes, not just its sign.
static int differ(const unsigned char* a, const unsigned char* b, u32 n, int text) {
    for (; n; --n, ++a, ++b) {
        if (*a != *b) return *a - *b;
        if (text && !*a) break;
    }
    return 0;
}

// Bits 28 and 29 only told the PS2 to bypass its cache; the memory is the same.
static u32 plain(u32 a) { return a >> 28 == 2 || a >> 28 == 3 ? a & 0x0fffffff : a; }
void n_memset(void) { memset(AT(plain(A0)), (int)R.r[5], A2); GIVE(A0); }
void n_memcpy(void) { memcpy(AT(A0), AT(A1), A2); GIVE(A0); }
void n_memmove(void) { memmove(AT(A0), AT(A1), A2); GIVE(A0); }
void n_memcmp(void) { GIVE(differ(AT(A0), AT(A1), A2, 0)); }
void n_memchr(void) {
    unsigned char* p = memchr(AT(A0), (int)R.r[5], A2);
    GIVE(p ? A0 + (u32)(p - AT(A0)) : 0);
}
void n_strchr(void) {
    char* p = strchr(TEXT(A0), (int)R.r[5]);
    GIVE(p ? A0 + (u32)(p - TEXT(A0)) : 0);
}
void n_strcat(void) { strcat(TEXT(A0), TEXT(A1)); GIVE(A0); }
void n_strcpy(void) { strcpy(TEXT(A0), TEXT(A1)); GIVE(A0); }
void n_strncat(void) { strncat(TEXT(A0), TEXT(A1), A2); GIVE(A0); }
void n_strncpy(void) { strncpy(TEXT(A0), TEXT(A1), A2); GIVE(A0); }
void n_strlen(void) { GIVE(strlen(TEXT(A0))); }
void n_strcmp(void) { GIVE(differ(AT(A0), AT(A1), ~0u, 1)); }
void n_strncmp(void) { GIVE(differ(AT(A0), AT(A1), A2, 1)); }
void n___muldi3(void) { R.r[2] = (s64)((u64)R.r[4] * (u64)R.r[5]); }
