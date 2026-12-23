// Included in the project-local pbkit translation unit, ahead of the chip's
// interrupt handler: keeps the first errors for the game to log.
#include "scanout.h"

volatile uint32_t ghx_faults;
volatile uint32_t ghx_reader[4]; // times the reader of the queue gave up; the first time, its state, where, and where it was to come back to
volatile GhxFault ghx_fault_seen[8];

static int ghx_fault(DWORD status, DWORD source, DWORD method, DWORD data)
{
    if (ghx_faults >= 1000) return 0; // it will not recover: stop, as pbkit does
    if (ghx_faults < 8) {
        volatile GhxFault* f = &ghx_fault_seen[ghx_faults];
        f->source = source;
        f->method = method;
        f->data = data;
        for (int i = 0; i < 32; ++i) f->state[i] = VIDEOREG(0x00400800 + i * 4);
    }
    ++ghx_faults;
    VIDEOREG(NV_PGRAPH_INTR) = NV_PGRAPH_INTR_ERROR_RESET | (status & NV_PGRAPH_INTR_NOTIFY_PENDING ? NV_PGRAPH_INTR_NOTIFY_RESET : 0);
    return 1;
}
