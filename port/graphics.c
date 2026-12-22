// GH2's PS2 drawing layer on this machine.
// NOT DRAWING YET: the game runs and loads, and every draw call is counted.
#include "runtime.h"
#include "functions.h"

#define A0 ((u32)R.r[4])
#define GIVE(v) (R.r[2] = (s32)(v))
static struct { u32 meshes, multimeshes, particles, rectangles, frames; } drawn;

// Fields of the game's renderer object, from its own Reset and SetRegister.
enum { WIDTH = 64, HEIGHT = 68, DEPTH = 72, SHADOW = 240, INTERLACE = 1288, PROGRESSIVE = 1292 };

void n_Reset__5PsRndiiibT4(void) {
    U32(A0 + WIDTH) = (u32)R.r[5];
    U32(A0 + HEIGHT) = (u32)R.r[6];
    U32(A0 + DEPTH) = (u32)R.r[7];
    U32(A0 + INTERLACE) = (u32)R.r[8];
    U32(A0 + PROGRESSIVE) = (u32)R.r[9];
    memset(AT(A0 + SHADOW), 0, 1024);
    say("screen %d x %d, %d bits\n", (s32)R.r[5], (s32)R.r[6], (s32)R.r[7]);
}
// The game's own copy of the graphics chip's settings stays correct.
void n_SetRegister__5PsRndiUlUl(void) {
    const u32 at = A0 + SHADOW + ((u32)R.r[5] & 127) * 8;
    const u64 value = R.r[6], mask = R.r[7];
    S64(at) = mask ? (S64(at) & ~mask) | (value & mask) : value;
}
void n_BeginDrawing__5PsRnd(void) {
    const u32 self = A0, sp = R.sp;
    ++drawn.frames;
    machine_wait_frame();
    f_001d58d0(); // the shared renderer's own BeginDrawing
    R.sp = sp;
    U32(0x3da4f4) = 0;
    R.r[4] = 0x417fa0;
    f_002cecf0();
    R.r[4] = R.r[2]; R.r[5] = 40000; R.r[6] = 0;
    f_002cef00();
    R.r[4] = (s32)self;
    if (drawn.frames % 60 == 0)
        say("frame %u: %u meshes, %u crowds, %u particles, %u rectangles\n", drawn.frames, drawn.meshes, drawn.multimeshes, drawn.particles, drawn.rectangles);
}
void n_DrawShowing__6PsMeshQ211RndDrawable8DrawType(void) { ++drawn.meshes; }
void n_DrawShowing__11PsMultiMeshQ211RndDrawable8DrawType(void) { ++drawn.multimeshes; }
void n_DrawShowing__13PsParticleSysQ211RndDrawable8DrawType(void) { ++drawn.particles; }
void n_DrawRect__5PsRndRCQ23Hmx4RectRCQ23Hmx5ColorP6RndMatPCQ23Hmx5ColorT4(void) { ++drawn.rectangles; }
#define NOTHING(name) void n_##name(void) { GIVE(0); }
NOTHING(Terminate__5PsRnd) NOTHING(DoPointTests__5PsRnd) NOTHING(VSync__5PsRnd) NOTHING(StopDrawing__5PsRnd)
NOTHING(SwapBuffers__5PsRnd) NOTHING(ClearZBuffer__5PsRnd) NOTHING(CopyBuf__5PsRndbffffUlUi)
NOTHING(DrawString__5PsRndPCcRC7Vector2RCQ23Hmx5Color) NOTHING(DrawLine__5PsRndRC7Vector3T1RCQ23Hmx5Colorb)
NOTHING(FlushPacket__5PsRnd) NOTHING(Select__5PsCam) NOTHING(Select__9PsEnviron) NOTHING(Select__5PsMatRUl)
NOTHING(Select__5PsTexQ25PsTex5Blend) NOTHING(LoadImage__5PsTexiiiiiPv) NOTHING(LoadMovie__5PsTexP5QWordiiiii)
NOTHING(LoadVram__5PsTex) NOTHING(MakeDrawTarget__5PsTex) NOTHING(FinishDrawTarget__5PsTex)
NOTHING(CopyFromScreen__5PsTexii) NOTHING(ClearVram__5PsTexb) NOTHING(DrawFaces__6PsMesh)
NOTHING(sceMpegInit) NOTHING(sceIpuInit)
