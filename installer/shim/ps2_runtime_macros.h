#pragma once
#define GPR_U32(ctx, n) ((ctx)->r[n])
#define SET_GPR_U32(ctx, n, v) ((ctx)->r[n] = (v))
