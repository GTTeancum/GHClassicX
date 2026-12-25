// Included in the project-local pbkit translation unit. The ISR records
// the address already programmed BEFORE requesting a change. The DPC
// independently reads it back and only releases an entry selected by ISR.
#include "scanout.h"

static volatile uint32_t ghx_tags[3];
static volatile uint64_t ghx_done[3];
static volatile uint32_t ghx_head, ghx_tail, ghx_enabled;
static volatile uint32_t ghx_before, ghx_selected, ghx_interrupt;
static volatile uint64_t ghx_tick;
static uint32_t ghx_wraps;
static uint64_t ghx_blank_at, ghx_period; // when the last refresh began, and how long one lasts
static uint32_t ghx_rescued, ghx_missed;
static int ghx_lazy;
static void ghx_tell(void);
static volatile GhxBlank ghx_events[256];
static KEVENT ghx_blanked; // stays set until waited for, so no refresh is missed

static void ghx_complete(unsigned index)
{
    ghx_done[index] = KeQueryPerformanceCounter();
}

static void ghx_select(void)
{
    const int next = pb_BackBufferNxtVBL;
    ghx_before = VIDEOREG(PCRTC_START) & 0x03ffffff;
    ghx_selected = 0;
    if (!pb_debug_screen_active && pb_BackBufferbReady[next]) {
        const unsigned index = pb_BackBufferIndex[next];
        VIDEOREG(PCRTC_START) = pb_FBAddr[index] & 0x03ffffff;
        ghx_selected = index + 1;
    }
    ghx_tick = KeQueryPerformanceCounter();
    ghx_interrupt = 1;
}

// A refresh that begins while an earlier interrupt still waits for its DPC
// has no ISR of its own: the chip's interrupts are off until then. Show the
// finished picture from here if the screen is still blank.
static void ghx_rescue(void)
{
    const uint64_t now = KeQueryPerformanceCounter();
    if (ghx_period) {
        uint64_t into = (now - ghx_blank_at) % ghx_period;
        if (into > ghx_period - 700) into = 0; // the clock and the screen differ a little: this is the one just begun
        ghx_blank_at = now - into;
        if (into < 3375 && !pb_debug_screen_active && pb_BackBufferbReady[pb_BackBufferNxtVBL]) { // 1 ms of about 1.4
            ghx_select();
            ghx_tick = now - into;
            ++ghx_rescued;
            return;
        }
    }
    if (pb_BackBufferbReady[pb_BackBufferNxtVBL]) ++ghx_missed;
}

static int ghx_observe(int next)
{
    if (ghx_interrupt) {
        const uint64_t since = ghx_tick - ghx_blank_at;
        if (since > 50000 && since < 70000) ghx_period = since; // 48 to 67 a second
        ghx_blank_at = ghx_tick;
    } else {
        ghx_rescue();
    }
    const unsigned after = VIDEOREG(PCRTC_START) & 0x03ffffff;
    const unsigned selected = ghx_selected;
    const int swap = selected && pb_BackBufferbReady[next] &&
                     pb_BackBufferIndex[next] == selected - 1;
    if (ghx_enabled) {
        // Nobody has looked for four seconds: of more refreshes only those that
        // show another picture are told, in the place of the last one.
        const int full = ghx_head - ghx_tail == 256;
        if (swap || !full) {
            volatile GhxBlank* b = &ghx_events[(ghx_head - full) & 255];
            b->tick = ghx_interrupt ? ghx_tick : KeQueryPerformanceCounter();
            b->blank = pb_vbl_counter;
            b->before = ghx_interrupt ? ghx_before : after;
            b->after = after;
            b->selected = swap ? pb_FBAddr[selected - 1] & 0x03ffffff : 0;
            b->frame = swap ? ghx_tags[selected - 1] : 0;
            b->completed = swap ? ghx_done[selected - 1] : 0;
            if (!full) ++ghx_head;
        }
        KeSetEvent(&ghx_blanked, 0, FALSE);
    }
    ghx_interrupt = ghx_selected = 0;
    return swap;
}

void ghx_begin_scanout(GhxBuffers* buffers)
{
    KeInitializeEvent(&ghx_blanked, SynchronizationEvent, FALSE);
    const KIRQL level = KeRaiseIrqlToDpcLevel();
    buffers->front = pb_FBAddr[0] & 0x03ffffff;
    buffers->depthPitch = pb_DepthStencilPitch;
    buffers->depthBytes = pb_DSSize;
    buffers->colorBytes = pb_FBSize;
    buffers->colorFormat = pb_ColorFmt;
    buffers->depthFormat = pb_DepthFmt;
    ghx_head = ghx_tail = 0;
    ghx_enabled = 1;
    ghx_lazy = 1;
    KfLowerIrql(level);
}

void ghx_end_scanout(void) { ghx_enabled = 0; }
uint32_t ghx_wrap_count(void) { return ghx_wraps; }
uint32_t ghx_rescue_count(void) { return ghx_rescued; }
uint32_t ghx_missed_count(void) { return ghx_missed; }

int ghx_next_blank(GhxBlank* out)
{
    if (ghx_head == ghx_tail) return 0;
    *out = ghx_events[ghx_tail & 255];
    ++ghx_tail;
    return 1;
}

void ghx_wait_blank(void)
{
    KeWaitForSingleObject(&ghx_blanked, Executive, KernelMode, FALSE, NULL);
}

int ghx_queue(uint32_t frame)
{
    ghx_tags[pb_back_index] = frame;
    const int full = pb_finished();
    ghx_tell();
    return full;
}
