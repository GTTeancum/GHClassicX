// Compare every translated function with a plain step-by-step reading of the
// original instructions, on random inputs or, with REPLAY=<folder>, on calls the
// game really made, over a copy of its memory. Written apart from translate.py.
#include "functions.h"
#include <windows.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

struct Registers R;
unsigned char *base_a, *base_b; // reference memory, translated memory
#undef AT
extern unsigned char* ps2_base;
enum { MEMORY = 32 << 20, ARENA = 0x1000000, ARENA_SIZE = 0x40000, RETURN = 0xdead0000u };

typedef union { u64 d[2]; s64 sd[2]; u32 w[4]; s32 sw[4]; float f[4]; } Q;
static Q r[32], vf[32], vacc, hilo;
static float fr[32], facc, q, vi;
static int cond;
static s64 hi1, lo1;
static u32 pc, steps, text_end = 0x3d9080;
static u32 journal[1 << 20], journaled, step_limit = 40000;
static const char* why;
static jmp_buf out;
#define SKIP(t) do { why = t; longjmp(out, 1); } while (0)

static unsigned char* at(u32 a, unsigned n, int write) {
    if (a >= MEMORY - 16 || a < 0x100000 || a % n) SKIP("address");
    if (write) {
        if (a < text_end) SKIP("writes code");
        if (journaled == 1 << 20) SKIP("too many writes");
        journal[journaled++] = a & ~15u;
    }
    return base_a + a;
}
#define RD(t, a) (*(t*)at(a, sizeof(t), 0))
#define WR(t, a, v) (*(t*)at(a, sizeof(t), 1) = (t)(v))
static float fdiv_(float a, float b) { return ps2_fdiv(a, b); }
static void store_bytes(u32 a, u64 v, int n) { for (int i = 0; i < n; ++i) WR(u8, a + i, v >> 8 * i); }
static u64 load_bytes(u32 a, int n) { u64 v = 0; for (int i = 0; i < n; ++i) v |= (u64)RD(u8, a + i) << 8 * i; return v; }

static void vector(u32 w) {
    unsigned mask = w >> 21 & 15, t = w >> 16 & 31, s = w >> 11 & 31, d = w >> 6 & 31, f = w & 63;
    Q a = vf[s], b = vf[t], o = {{0}};
    unsigned k = f >= 60 ? 64 + (d << 2 | (f & 3)) : f, dest = f >= 60 ? 99 : d;
    int kind = -1; // add, sub, madd, msub, max, min, mul
    float x[4];
    for (int i = 0; i < 4; ++i) x[i] = b.f[i];
    if (k < 28) { kind = k >> 2; for (int i = 0; i < 4; ++i) x[i] = b.f[k & 3]; }
    else if (k >= 40 && k <= 47 && k != 46) kind = (int[]){0, 2, 6, 4, 1, 3, -1, 5}[k - 40];
    else if (k >= 28 && k < 40) {
        static const int kinds[] = {6, 4, 6, 5, 0, 2, 0, 2, 1, 3, 1, 3};
        static const char from_q[] = {1, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0};
        kind = kinds[k - 28];
        for (int i = 0; i < 4; ++i) x[i] = from_q[k - 28] ? q : vi;
    } else if (k >= 64 && k < 80) { kind = (k - 64) >> 2; for (int i = 0; i < 4; ++i) x[i] = b.f[k & 3]; }
    else if (k >= 88 && k < 92) { kind = 6; for (int i = 0; i < 4; ++i) x[i] = b.f[k & 3]; }
    else if (k >= 104 && k <= 109 && k != 107) kind = (int[]){0, 2, 6, -1, 1, 3}[k - 104];
    if (kind >= 0) {
        for (int i = 0; i < 4; ++i) {
            float m = a.f[i] * x[i];
            o.f[i] = kind == 0 ? a.f[i] + x[i] : kind == 1 ? a.f[i] - x[i] : kind == 2 ? vacc.f[i] + m :
                     kind == 3 ? vacc.f[i] - m : kind == 4 ? (a.f[i] > x[i] ? a.f[i] : x[i]) :
                     kind == 5 ? (a.f[i] < x[i] ? a.f[i] : x[i]) : m;
        }
    } else if (k == 46 || k == 110) {
        o.f[0] = a.f[1] * b.f[2]; o.f[1] = a.f[2] * b.f[0]; o.f[2] = a.f[0] * b.f[1];
        if (k == 46) for (int i = 0; i < 3; ++i) o.f[i] = vacc.f[i] - o.f[i];
        mask = 14;
    } else if (k >= 80 && k < 88) {
        const float scale = (float[]){1, 16, 4096, 32768}[k & 3];
        for (int i = 0; i < 4; ++i)
            if (k < 84) o.f[i] = (float)a.sw[i] / scale; else o.w[i] = ps2_trunc(a.f[i] * scale);
        dest = t;
    } else if (k == 93) { for (int i = 0; i < 4; ++i) o.w[i] = a.w[i] & 0x7fffffff; dest = t; }
    else if (k == 112) { o = a; dest = t; }
    else if (k == 113) { for (int i = 0; i < 4; ++i) o.w[i] = a.w[(i + 1) & 3]; dest = t; }
    else if (k == 120) { q = fdiv_(a.f[mask & 3], b.f[mask >> 2]); return; }
    else if (k == 121) { q = sqrtf(fabsf(b.f[mask >> 2])); return; }
    else if (k == 122) { q = fdiv_(a.f[mask & 3], sqrtf(fabsf(b.f[mask >> 2]))); return; }
    else if (k == 111 || k == 123) return;
    else SKIP("vector op");
    Q* target = dest == 99 ? &vacc : &vf[dest];
    if (dest == 0) return;
    for (int i = 0; i < 4; ++i) if (mask & (8 >> i)) target->w[i] = o.w[i];
}

static void step(u32 w, u32 here) {
    const unsigned op = w >> 26, s = w >> 21 & 31, t = w >> 16 & 31, d = w >> 11 & 31, h = w >> 6 & 31, f = w & 63;
    const s64 im = (s16)w; const u64 um = (u16)w; const u32 a = r[s].w[0] + (s32)im;
    #define LO(x) r[x].sd[0]
    #define SETW(x, v) (LO(x) = (s32)(v))
    switch (op) {
    case 0:
        switch (f) {
        case 0: SETW(d, r[t].w[0] << h); break;
        case 2: SETW(d, r[t].w[0] >> h); break;
        case 3: SETW(d, r[t].sw[0] >> h); break;
        case 4: SETW(d, r[t].w[0] << (r[s].w[0] & 31)); break;
        case 6: SETW(d, r[t].w[0] >> (r[s].w[0] & 31)); break;
        case 7: SETW(d, r[t].sw[0] >> (r[s].w[0] & 31)); break;
        case 10: if (!LO(t)) LO(d) = LO(s); break;
        case 11: if (LO(t)) LO(d) = LO(s); break;
        case 15: break;
        case 16: LO(d) = hilo.sd[1]; break;
        case 17: hilo.sd[1] = LO(s); break;
        case 18: LO(d) = hilo.sd[0]; break;
        case 19: hilo.sd[0] = LO(s); break;
        case 20: r[d].d[0] = r[t].d[0] << (r[s].w[0] & 63); break;
        case 22: r[d].d[0] = r[t].d[0] >> (r[s].w[0] & 63); break;
        case 23: LO(d) = LO(t) >> (r[s].w[0] & 63); break;
        case 24: { s64 p = (s64)r[s].sw[0] * r[t].sw[0]; hilo.sd[0] = (s32)p; hilo.sd[1] = (s32)(p >> 32); LO(d) = (s32)p; break; }
        case 25: { u64 p = (u64)r[s].w[0] * r[t].w[0]; hilo.sd[0] = (s32)p; hilo.sd[1] = (s32)(p >> 32); LO(d) = (s32)p; break; }
        case 26: if (!r[t].w[0]) SKIP("divide by zero");
            if (r[t].sw[0] == -1) { hilo.sd[0] = (s32)-r[s].w[0]; hilo.sd[1] = 0; }
            else { hilo.sd[0] = r[s].sw[0] / r[t].sw[0]; hilo.sd[1] = r[s].sw[0] % r[t].sw[0]; } break;
        case 27: if (!r[t].w[0]) SKIP("divide by zero");
            hilo.sd[0] = (s32)(r[s].w[0] / r[t].w[0]); hilo.sd[1] = (s32)(r[s].w[0] % r[t].w[0]); break;
        case 32: case 33: SETW(d, r[s].w[0] + r[t].w[0]); break;
        case 34: case 35: SETW(d, r[s].w[0] - r[t].w[0]); break;
        case 36: r[d].d[0] = r[s].d[0] & r[t].d[0]; break;
        case 37: r[d].d[0] = r[s].d[0] | r[t].d[0]; break;
        case 38: r[d].d[0] = r[s].d[0] ^ r[t].d[0]; break;
        case 39: r[d].d[0] = ~(r[s].d[0] | r[t].d[0]); break;
        case 42: LO(d) = LO(s) < LO(t); break;
        case 43: LO(d) = r[s].d[0] < r[t].d[0]; break;
        case 44: case 45: r[d].d[0] = r[s].d[0] + r[t].d[0]; break;
        case 46: case 47: r[d].d[0] = r[s].d[0] - r[t].d[0]; break;
        case 56: r[d].d[0] = r[t].d[0] << h; break;
        case 58: r[d].d[0] = r[t].d[0] >> h; break;
        case 59: LO(d) = LO(t) >> h; break;
        case 60: r[d].d[0] = r[t].d[0] << (h + 32); break;
        case 62: r[d].d[0] = r[t].d[0] >> (h + 32); break;
        case 63: LO(d) = LO(t) >> (h + 32); break;
        default: SKIP("special op");
        } break;
    case 8: case 9: SETW(t, a); break;
    case 10: LO(t) = LO(s) < im; break;
    case 11: LO(t) = r[s].d[0] < (u64)im; break;
    case 12: r[t].d[0] = r[s].d[0] & um; break;
    case 13: r[t].d[0] = r[s].d[0] | um; break;
    case 14: r[t].d[0] = r[s].d[0] ^ um; break;
    case 15: SETW(t, w << 16); break;
    case 24: case 25: LO(t) = r[s].d[0] + (u64)im; break;
    case 26: { int n = (a & 7) + 1; u64 v = load_bytes(a & ~7u, n); int sh = 8 * (8 - n);
        r[t].d[0] = sh ? v << sh | (r[t].d[0] & ((1ull << sh) - 1)) : v; break; }
    case 27: { int n = 8 - (a & 7); u64 v = load_bytes(a, n); r[t].d[0] = n == 8 ? v : v | (r[t].d[0] >> 8 * n << 8 * n); break; }
    case 34: { int n = (a & 3) + 1; u32 v = load_bytes(a & ~3u, n); int sh = 8 * (4 - n);
        SETW(t, sh ? v << sh | (r[t].w[0] & ((1u << sh) - 1)) : v); break; }
    case 38: { int n = 4 - (a & 3); u32 v = load_bytes(a, n); if (n == 4) SETW(t, v); else r[t].w[0] = v | (r[t].w[0] >> 8 * n << 8 * n); break; }
    case 44: { int n = (a & 7) + 1; store_bytes(a & ~7u, r[t].d[0] >> 8 * (8 - n), n); break; }
    case 45: store_bytes(a, r[t].d[0], 8 - (a & 7)); break;
    case 42: { int n = (a & 3) + 1; store_bytes(a & ~3u, r[t].w[0] >> 8 * (4 - n), n); break; }
    case 46: store_bytes(a, r[t].w[0], 4 - (a & 3)); break;
    case 30: { Q v = RD(Q, a & ~15u); r[t] = v; break; }
    case 31: *(Q*)at(a & ~15u, 16, 1) = r[t]; break;
    case 32: LO(t) = RD(int8_t, a); break;
    case 33: LO(t) = RD(int16_t, a); break;
    case 35: LO(t) = RD(s32, a); break;
    case 36: LO(t) = RD(u8, a); break;
    case 37: LO(t) = RD(u16, a); break;
    case 39: LO(t) = RD(u32, a); break;
    case 40: WR(u8, a, r[t].w[0]); break;
    case 41: WR(u16, a, r[t].w[0]); break;
    case 43: WR(u32, a, r[t].w[0]); break;
    case 55: LO(t) = RD(s64, a); break;
    case 63: WR(s64, a, LO(t)); break;
    case 47: case 51: break;
    case 49: fr[t] = RD(float, a); break;
    case 57: WR(float, a, fr[t]); break;
    case 54: { Q v = RD(Q, a & ~15u); if (t) vf[t] = v; break; }
    case 62: WR(u32, a & ~15u, 0); *(Q*)(base_a + (a & ~15u)) = vf[t]; break;
    case 17:
        if (s == 0) SETW(t, ps2_bits(fr[d]));
        else if (s == 4) fr[d] = ps2_float(r[t].w[0]);
        else if (s == 20 && f == 32) fr[h] = (float)(s32)ps2_bits(fr[d]);
        else if (s == 16) switch (f) {
            case 0: fr[h] = fr[d] + fr[t]; break; case 1: fr[h] = fr[d] - fr[t]; break;
            case 2: fr[h] = fr[d] * fr[t]; break; case 3: fr[h] = fdiv_(fr[d], fr[t]); break;
            case 4: fr[h] = sqrtf(fabsf(fr[t])); break; case 5: fr[h] = fabsf(fr[d]); break;
            case 6: fr[h] = fr[d]; break; case 7: fr[h] = -fr[d]; break;
            case 24: facc = fr[d] + fr[t]; break; case 36: fr[h] = ps2_float(ps2_trunc(fr[d])); break;
            case 50: cond = fr[d] == fr[t]; break; case 52: cond = fr[d] < fr[t]; break;
            case 54: cond = fr[d] <= fr[t]; break; default: SKIP("float op");
        } else SKIP("float op");
        break;
    case 18:
        if (s >= 16) vector(w);
        else if (s == 1) r[t] = vf[d]; else if (s == 5) { if (d) vf[d] = r[t]; }
        else if (s == 2 && d == 22) SETW(t, ps2_bits(q)); else if (s == 6 && d == 22) q = ps2_float(r[t].w[0]);
        else if (s == 6 && d == 21) vi = ps2_float(r[t].w[0]); else SKIP("vector control");
        break;
    case 28:
        if (f == 0) { s64 p = (s64)((u64)(u32)hilo.sd[0] | (u64)hilo.sd[1] << 32) + (s64)r[s].sw[0] * r[t].sw[0];
            hilo.sd[0] = (s32)p; hilo.sd[1] = (s32)(p >> 32); LO(d) = (s32)p; }
        else if (f == 24 || f == 25) { u64 p = f == 24 ? (u64)((s64)r[s].sw[0] * r[t].sw[0]) : (u64)r[s].w[0] * r[t].w[0];
            lo1 = (s32)p; hi1 = (s32)(p >> 32); LO(d) = lo1; }
        else if (f == 16) LO(d) = hi1; else if (f == 18) LO(d) = lo1;
        else { Q x = r[s], y = r[t], z;
            if (f == 9 && h == 14) { z.d[0] = y.d[0]; z.d[1] = x.d[0]; }
            else if (f == 41 && h == 14) { z.d[0] = x.d[1]; z.d[1] = y.d[1]; }
            else if (f == 8 && h == 18) { z.w[0] = y.w[0]; z.w[1] = x.w[0]; z.w[2] = y.w[1]; z.w[3] = x.w[1]; }
            else if (f == 40 && h == 18) { z.w[0] = y.w[2]; z.w[1] = x.w[2]; z.w[2] = y.w[3]; z.w[3] = x.w[3]; }
            else if (f == 9 && h == 18) { z.d[0] = x.d[0] & y.d[0]; z.d[1] = x.d[1] & y.d[1]; }
            else if (f == 9 && h == 19) { z.d[0] = x.d[0] ^ y.d[0]; z.d[1] = x.d[1] ^ y.d[1]; }
            else if (f == 41 && h == 18) { z.d[0] = x.d[0] | y.d[0]; z.d[1] = x.d[1] | y.d[1]; }
            else if (f == 41 && h == 19) { z.d[0] = ~(x.d[0] | y.d[0]); z.d[1] = ~(x.d[1] | y.d[1]); }
            else SKIP("multimedia op");
            r[d] = z; }
        break;
    default: SKIP("op");
    }
    r[0].d[0] = r[0].d[1] = 0;
    (void)here;
}

static void reference(u32 start) {
    pc = start;
    r[31].sd[0] = (s32)RETURN;
    for (steps = 0; pc != RETURN; ++steps) {
        if (steps > step_limit) SKIP("too long");
        if (pc < 0x100000 || pc >= text_end || pc & 3) SKIP("wild jump");
        const u32 w = *(u32*)(base_a + pc);
        const unsigned op = w >> 26, s = w >> 21 & 31, t = w >> 16 & 31, f = w & 63;
        int branch = 1, take = 0, likely = 0;
        u32 to = pc + 4 + ((s32)(s16)w << 2);
        if (op == 0 && (f == 8 || f == 9)) { to = r[s].w[0]; take = 1; if (f == 9) r[w >> 11 & 31].sd[0] = (s32)(pc + 8); }
        else if (op == 2 || op == 3) { to = (pc & 0xf0000000) | (w & 0x3ffffff) << 2; take = 1; if (op == 3) r[31].sd[0] = (s32)(pc + 8); }
        else if (op == 4 || op == 20) take = r[s].d[0] == r[t].d[0];
        else if (op == 5 || op == 21) take = r[s].d[0] != r[t].d[0];
        else if (op == 6 || op == 22) take = r[s].sd[0] <= 0;
        else if (op == 7 || op == 23) take = r[s].sd[0] > 0;
        else if (op == 1 && t < 4) { take = t & 1 ? r[s].sd[0] >= 0 : r[s].sd[0] < 0; likely = t > 1; }
        else if (op == 17 && s == 8) { take = t & 1 ? cond : !cond; likely = t > 1; }
        else branch = 0;
        likely |= op >= 20 && op < 24;
        if (branch) {
            if (take || !likely) step(*(u32*)(base_a + pc + 4), pc + 4);
            pc = take ? to : pc + 8;
        } else {
            if (getenv("TRACE")) printf("%x %08x f:", pc, w);
            step(w, pc); pc += 4;
            if (getenv("TRACE")) { for (int i = 0; i < 4; ++i) printf(" %g", fr[i]); printf(" f12 %g f20 %g r2 %x r3 %x r4 %x c %d\n", fr[12], fr[20], r[2].w[0], r[3].w[0], r[4].w[0], cond); }
        }
    }
}

static jmp_buf crash;
static volatile int inside;
static u32 crash_code, crash_at;
static LONG CALLBACK fault(EXCEPTION_POINTERS* e) {
    if (!inside) return EXCEPTION_CONTINUE_SEARCH;
    crash_code = e->ExceptionRecord->ExceptionCode;
    if (getenv("DETAIL")) printf("  kind %d rip %llx (image %llx) data %llx base %p rsp %llx\n", (int)e->ExceptionRecord->ExceptionInformation[0], e->ContextRecord->Rip, e->ContextRecord->Rip - (u64)GetModuleHandle(0), e->ExceptionRecord->ExceptionInformation[1], base_b, e->ContextRecord->Rsp);
    crash_at = e->ExceptionRecord->NumberParameters > 1 ? (u32)(e->ExceptionRecord->ExceptionInformation[1] - (ULONG_PTR)base_b) : 0;
    inside = 0;
    longjmp(crash, 1);
}
static void** entries;
void* PASS ps2_find(u32 a) {
    if (a >= text_end || !entries[a >> 2]) { crash_code = 1; crash_at = a; inside = 0; longjmp(crash, 1); }
    return entries[a >> 2];
}
extern const struct ps2_known ps2_all[]; // every function, called with what it takes in R
extern const unsigned ps2_all_count;
void ps2_trap(u32 a) { crash_code = 2; crash_at = a; inside = 0; longjmp(crash, 1); }
void ps2_missing(u32 a) { crash_code = 3; crash_at = a; inside = 0; longjmp(crash, 1); }
void ps2_break(void) { crash_code = 4; inside = 0; longjmp(crash, 1); }
u32 ps2_count(void) { return 0; }

static u32 seed;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static u32 value(void) {
    switch (rnd() % 8) {
    case 0: case 1: case 2: return ARENA + (rnd() % (ARENA_SIZE - 4096) & ~15u);
    case 3: return rnd() % 8;
    case 4: return rnd() % 200;
    case 5: return -(rnd() % 20);
    default: return ps2_bits((float)(s32)(rnd() % 20001 - 10000) / 128.f);
    }
}

struct Call { u32 address, sp; s32 r[8]; float f[8]; }; // as build/port/snap.py writes them, by address
static struct Call* calls;
static unsigned call_count;
static void replay_from(const char* folder) {
    char path[300];
    sprintf(path, "%s/memory.bin", folder);
    FILE* f = fopen(path, "rb");
    fseek(f, text_end, SEEK_SET); fread(base_a + text_end, 1, MEMORY - text_end, f); fclose(f); // the code itself stays the disc's
    sprintf(path, "%s/calls.bin", folder);
    f = fopen(path, "rb"); fseek(f, 0, SEEK_END); call_count = ftell(f) / sizeof *calls; rewind(f);
    calls = malloc(call_count * sizeof *calls); fread(calls, sizeof *calls, call_count, f); fclose(f);
    step_limit = 300000;
}

int main(int argc, char** argv) {
    const int part = atoi(argv[1]), parts = atoi(argv[2]), rounds = atoi(argv[3]);
    base_a = VirtualAlloc(0, MEMORY, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    base_b = VirtualAlloc(0, 1ull << 32, MEM_RESERVE, PAGE_READWRITE);
    VirtualAlloc(base_b, MEMORY, MEM_COMMIT, PAGE_READWRITE);
    ps2_base = base_b;
    FILE* f = fopen("build/port/image.bin", "rb");
    fread(base_a + 0x100000, 1, MEMORY - 0x100000, f); fclose(f);
    entries = calloc(text_end >> 2, sizeof *entries);
    for (unsigned i = 0; i < ps2_entry_count; ++i) entries[ps2_entries[i].address >> 2] = ps2_entries[i].code;
    seed = 12345;
    if (getenv("REPLAY")) replay_from(getenv("REPLAY"));
    else for (u32 a = ARENA; a < ARENA + ARENA_SIZE; a += 4) *(u32*)(base_a + a) = value();
    memcpy(base_b, base_a, MEMORY);
    unsigned char* clean = VirtualAlloc(0, MEMORY, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    memcpy(clean, base_a, MEMORY);
    AddVectoredExceptionHandler(1, fault);
    _mm_setcsr(0x1f80 | 0x6000 | 0x8000); // toward zero, tiny results to zero
    unsigned leftovers = 0, tested = 0, runs = 0, bad = 0, skipped = 0;
    unsigned long long total_steps = 0;
    for (unsigned i = part; i < ps2_all_count; i += parts) {
        const u32 a = ps2_all[i].address;
        if (argc > 4 && a != strtoul(argv[4], 0, 16)) continue;
        unsigned good = 0, first = 0;
        while (calls && first < call_count && calls[first].address != a) ++first;
        for (int n = argc > 5 ? atoi(argv[5]) : 0; calls ? first + n < call_count && calls[first + n].address == a : n < rounds; ++n) {
            const struct Call* c = calls ? &calls[first + n] : 0;
            const u32 STACK = c ? c->sp : 0x1f00000;
            seed = a * 2654435761u + n * 7919u + 1;
            memset(r, 0, sizeof r); memset(fr, 0, sizeof fr); memset(vf, 0, sizeof vf); memset(&R, 0, sizeof R);
            memset(&vacc, 0, sizeof vacc); memset(&hilo, 0, sizeof hilo); vf[0].f[3] = 1; q = vi = facc = 0; cond = 0; hi1 = lo1 = 0;
            for (int k = 4; k < 12; ++k) R.r[k] = r[k].sd[0] = (s32)(k == 4 && n % 4 ? ARENA + (rnd() % 0x20000 & ~15u) : value());
            for (int k = 12; k < 20; ++k) R.f[k] = fr[k] = (float)(s32)(rnd() % 4001 - 2000) / 64.f;
            if (c) for (int k = 0; k < 8; ++k) { R.r[4 + k] = r[4 + k].sd[0] = c->r[k]; R.f[12 + k] = fr[12 + k] = c->f[k]; }
            r[29].sd[0] = R.sp = STACK; r[28].sd[0] = GP_VALUE;
            journaled = 0; why = 0;
            if (!setjmp(out)) reference(a);
            int failed = 0, unset = 0;
            if (!why) {
                total_steps += steps;
                if (!setjmp(crash)) { inside = 1; ps2_all[i].code(); inside = 0; } else failed = 1;
                _mm_setcsr(0x1f80 | 0x6000 | 0x8000);
                char text[200] = "";
                if (failed) sprintf(text, "stopped %x at %x", crash_code, crash_at);
                else {
                    if (R.sp != STACK) failed = 1, sprintf(text, "stack %x", R.sp);
                    // Functions that are known to give nothing may leave anything there.
                    if (!ps2_all[i].gives) unset = r[2].sw[0] != 0;
                    else if ((s32)R.r[2] != r[2].sw[0]) failed = 1, sprintf(text, "result %x, expected %x", (u32)R.r[2], r[2].w[0]);
                    if (ps2_all[i].gives_float && ps2_bits(R.f[0]) != ps2_bits(fr[0]) && !(fabsf(fr[0]) > 1e38f)) failed = 1, sprintf(text, "float %g, expected %g", R.f[0], fr[0]);
                    for (unsigned k = 0; k < journaled; ++k) {
                        const u32 at = journal[k];
                        if (at >= STACK - 0x100000 && at < STACK) continue;
                        for (unsigned n4 = 0; n4 < 16; n4 += 4) {
                            const u32 x = *(u32*)(base_a + at + n4), y = *(u32*)(base_b + at + n4);
                            // The PS2 has neither infinities nor NaNs, so their exact bits mean nothing.
                            if (x == y || ((x & 0x7f800000) == 0x7f800000 && (y & 0x7f800000) == 0x7f800000)) continue;
                            failed = 1; sprintf(text, "memory %x: %x, expected %x", at + n4, y, x); break;
                        }
                    }
                }
                ++runs; ++good;
                leftovers += unset;
                if (failed) { ++bad; printf("BAD %08x round %d: %s\n", a, n, text); }
            }
            // Put both memories back.
            for (unsigned k = 0; k < journaled; ++k) {
                const u32 at = journal[k];
                memcpy(base_a + at, clean + at, 16); memcpy(base_b + at, clean + at, 16);
            }
            if (failed) { memcpy(base_b + 0x3d0000, base_a + 0x3d0000, MEMORY - 0x3d0000); break; }
        }
        if (good) {
            ++tested;
            // A translated function must not write anywhere the original did not.
            // (Below the stack pointer it may: that is where it keeps things.)
            const unsigned span = calls ? 0x1ea0000 : 0x1d00000;
            if ((calls || tested % 16 == 0) && memcmp(clean + 0x100000, base_b + 0x100000, span)) {
                printf("STRAY write at or before %08x\n", a); ++bad;
                memcpy(base_b + 0x100000, clean + 0x100000, span);
            }
        } else ++skipped;
    }
    printf("PART %d tested %u runs %u bad %u skipped %u unset %u steps %llu\n", part, tested, runs, bad, skipped, leftovers, total_steps);
    return 0;
}
