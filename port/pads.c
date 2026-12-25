// Guitars and gamepads in the Xbox's own sockets, handed on as the PS2 would have them.
// The toolkit's USB driver tells of every report in an interrupt; the game reads what came last, once a picture.
#include "runtime.h"
#include <usbh_lib.h>
#include <hub.h>
#include <ohci.h>
#include <xid_driver.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>
#undef R

enum { L2 = 1, R2 = 2, L1 = 4, R1 = 8, TRIANGLE = 0x10, CIRCLE = 0x20, CROSS = 0x40, SQUARE = 0x80, SELECT = 0x100, START = 0x800,
       PAD_UP = 0x1000, PAD_RIGHT = 0x2000, PAD_DOWN = 0x4000, PAD_LEFT = 0x8000, PADS = CONFIG_XID_MAX_DEV };
static struct Pad {
    xid_dev_t* volatile device;
    int socket; // 0..3, as numbered on the console
    xid_gamepad_in now;
    volatile u32 pressed, down; // since last read, and at the last report
    volatile u32 reports;
    UTR_T* volatile stopped; // a reading that went wrong and has to be asked for again
    int guitar, resting, leaving;
} pads[PADS];

// An Xbox has no guitar kind of its own: a guitar comes through an adapter, as a gamepad. Its whammy bar, on the right
// stick, rests at the very end of its way, where nobody leaves a stick; and nothing ever comes from its left stick.
static u32 held(const struct Pad* p) {
    const xid_gamepad_in* g = &p->now;
    enum { PUSHED = 0x20, PULLED = 0x40 };
    u32 b = 0;
    if (g->dButtons & 1) b |= PAD_UP;
    if (g->dButtons & 2) b |= PAD_DOWN;
    if (g->dButtons & 0x10) b |= START;
    if (g->dButtons & 0x20) b |= SELECT;
    if (p->guitar) {
        if (g->a > PUSHED) b |= R2; // green, red, yellow, blue, orange
        if (g->b > PUSHED) b |= CIRCLE;
        if (g->y > PUSHED) b |= TRIANGLE;
        if (g->x > PUSHED) b |= CROSS;
        if (g->white > PUSHED) b |= SQUARE;
        if (g->rightStickY > 24000) b |= SELECT; // raised: star power
        return b;
    }
    if (g->dButtons & 4) b |= PAD_LEFT;
    if (g->dButtons & 8) b |= PAD_RIGHT;
    if (g->a > PUSHED) b |= CROSS;
    if (g->b > PUSHED) b |= TRIANGLE; // goes back in GH2's menus
    if (g->x > PUSHED) b |= SQUARE;
    if (g->y > PUSHED) b |= CIRCLE;
    if (g->l > PULLED) b |= L2; // GH2's frets for a gamepad: L2 L1 R1 R2 and X
    if (g->white > PUSHED) b |= L1;
    if (g->black > PUSHED) b |= R1;
    if (g->r > PULLED) b |= R2;
    return b;
}
static void arrived(UTR_T* utr) { // in the interrupt
    xid_dev_t* const d = utr->context;
    struct Pad* const p = d ? d->user_data : 0;
    if (!p) return;
    if (utr->status < 0) { if (utr->status != USBH_ERR_ABORT) p->stopped = utr; return; }
    if (utr->xfer_len >= sizeof p->now) {
        memcpy(&p->now, utr->buff, sizeof p->now);
        ++p->reports;
        const u32 b = held(p);
        p->pressed |= b & ~p->down;
        p->down = b;
    }
    utr->xfer_len = 0;
    utr->bIsTransferDone = 0;
    if (usbh_int_xfer(utr) != USBH_OK) p->stopped = utr;
}
static int socket_of(xid_dev_t* d) {
    static const int at[5] = {0, 2, 3, 0, 1}; // the hub's numbers are not the console's
    const int built_in = (XboxHardwareInfo.Flags & XBOX_HW_FLAG_INTERNAL_USB_HUB) != 0;
    for (UDEV_T* u = d->iface->udev; u;) {
        UDEV_T* const above = u->parent ? u->parent->iface->udev : 0;
        if (built_in ? above && !above->parent : !u->parent) return u->port_num >= 1 && u->port_num <= 4 ? at[u->port_num] : 0;
        u = above;
    }
    return 0;
}
static void came(xid_dev_t* d, int unused) {
    (void)unused;
    if (d->xid_desc.bType != XID_TYPE_GAMECONTROLLER) return;
    for (int i = 0; i < PADS; ++i) if (!pads[i].device) {
        struct Pad* const p = &pads[i];
        memset(p, 0, sizeof *p);
        p->socket = socket_of(d);
        p->device = d;
        d->user_data = p;
        const int answer = usbh_xid_read(d, 0, arrived);
        say("pads: %04x:%04x kind %02x in socket %d%s\n", d->idVendor, d->idProduct, d->xid_desc.bSubType, p->socket + 1, answer == USBH_OK ? "" : ", but it cannot be read");
        return;
    }
}
static void went(xid_dev_t* d, int unused) {
    (void)unused;
    struct Pad* const p = d->user_data;
    d->user_data = 0;
    if (p) { say("pads: the one in socket %d is gone\n", p->socket + 1); p->device = 0; }
}
// One bad reading stops the line to a controller until somebody lets it go on.
static void again(struct Pad* p) {
    UTR_T* const utr = p->stopped;
    ED_T* const line = utr->ep ? utr->ep->hw_pipe : 0;
    say("pads: socket %d, a reading went wrong (%d), once more\n", p->socket + 1, (int)utr->status);
    p->stopped = 0;
    if (line) *(volatile uint32_t*)&line->HeadP &= ~ED_HEADP_HALT;
    utr->xfer_len = 0;
    utr->bIsTransferDone = 0;
    if (usbh_int_xfer(utr) != USBH_OK) p->stopped = utr;
}
// Both triggers, Back and black: to the dashboard, as in Perfect Dark X. Held a moment, since three of them are frets.
void machine_go_home(void);
static void leave(struct Pad* p) {
    const xid_gamepad_in* g = &p->now;
    const int all = g->l > 100 && g->r > 100 && g->black > 32 && (g->dButtons & 0x20);
    p->leaving = all ? p->leaving + 1 : 0;
    if (p->leaving == 7) machine_go_home();
}
static DWORD WINAPI pads_thread(LPVOID unused) { // looks for new ones; asking one what it is takes a while
    (void)unused;
    usbh_core_init();
    usbh_xid_init();
    usbh_install_xid_conn_callback(came, went);
    for (;; Sleep(100)) {
        usbh_pooling_hubs(); // one pulled out is gone after this
        for (int i = 0; i < PADS; ++i) if (pads[i].device) {
            if (pads[i].stopped) again(&pads[i]);
            leave(&pads[i]);
        }
    }
}
void pads_start(void) {
    const HANDLE t = CreateThread(0, 16 << 10, pads_thread, 0, 0, 0);
    if (!t) { say("pads: no thread\n"); return; }
    SetThreadPriority(t, THREAD_PRIORITY_HIGHEST);
}
int machine_pad(int player, u32* buttons, u8 sticks[4]) {
    struct Pad* p = 0;
    // The first two sockets are the players'. One in the others serves a player whose own is empty.
    for (int i = 0; i < PADS; ++i) if (pads[i].device && pads[i].reports && pads[i].socket == player) p = &pads[i];
    for (int i = 0; i < PADS && !p; ++i) if (pads[i].device && pads[i].reports && pads[i].socket == player + 2) p = &pads[i];
    if (!p) return 0;
    const xid_gamepad_in g = p->now;
    const int still = abs(g.leftStickX) < 600 && abs(g.leftStickY) < 600 && !g.l && !g.r;
    if (!p->guitar) {
        p->resting = still && g.rightStickX < -32000 ? p->resting + 1 : 0;
        if (p->resting > 30) { p->guitar = 1; say("pads: socket %d is a guitar\n", p->socket + 1); }
    } else if (!still && (abs(g.leftStickX) > 16000 || g.l > 128 || g.r > 128)) { p->guitar = p->resting = 0; say("pads: socket %d is a gamepad\n", p->socket + 1); }
    const KIRQL level = KeRaiseIrqlToDpcLevel();
    *buttons = p->down | p->pressed; // one let go again already still counts once
    p->pressed = 0;
    KfLowerIrql(level);
    sticks[0] = sticks[1] = sticks[2] = 128;
    const int bar = p->guitar ? (g.rightStickX + 32768) / 512 : g.leftStickY > 0 ? g.leftStickY / 256 : 0; // 0 to 127
    sticks[3] = (u8)(128 - bar);
    return p->guitar ? 2 : 1;
}
