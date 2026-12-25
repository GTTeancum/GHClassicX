// Guitars and gamepads in the Xbox's own sockets, handed on as the PS2 would have them.
// The toolkit's USB driver tells of every report in an interrupt; the game reads what came last, once a picture.
#include <stdio.h>
#include <stdarg.h>
#include "runtime.h"
#include <usbh_lib.h>
#include <hub.h>
#include <ohci.h>
#include <xid_driver.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>
#undef R

enum { L2 = 1, R2 = 2, L1 = 4, R1 = 8, TRIANGLE = 0x10, CIRCLE = 0x20, CROSS = 0x40, SQUARE = 0x80, SELECT = 0x100, START = 0x800,
       PAD_UP = 0x1000, PAD_RIGHT = 0x2000, PAD_DOWN = 0x4000, PAD_LEFT = 0x8000, WIRED = CONFIG_XID_MAX_DEV, PADS = WIRED + 4 }; // after the wired ones, a wireless receiver's four
static struct Pad {
    void* volatile device; // the toolkit's, for a wired one; for a wireless one its line on the receiver
    int socket; // 0..3, as numbered on the console
    xid_gamepad_in now;
    volatile u32 pressed, down; // since last read, and at the last report
    volatile u32 reports;
    UTR_T* volatile stopped; // a reading that went wrong and has to be asked for again
    volatile int leaving;
    int guitar, resting;
    // wireless: its two lines, what it said it is, and what is still to be told to it
    UTR_T *in, *out;
    volatile int here, kind, ask, light, answered, shown;
    int told, told_kind, settled, kept;
    volatile u32 linked, last; // it was announced; when it last sent its buttons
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
// Both triggers, Back and black: to the dashboard at once, by the same measures as Perfect Dark X.
void machine_go_home(void); // xbox.c
static int leaves(const xid_gamepad_in* g) { return g->l > 157 && g->r > 157 && g->black > 32 && (g->dButtons & 0x20); }
static void took(struct Pad* p) {
    ++p->reports;
    if (leaves(&p->now)) p->leaving = 1;
    const u32 b = held(p);
    p->pressed |= b & ~p->down;
    p->down = b;
}
static void arrived(UTR_T* utr) { // in the interrupt
    xid_dev_t* const d = utr->context;
    struct Pad* const p = d ? d->user_data : 0;
    if (!p) return;
    if (utr->status < 0) { if (utr->status != USBH_ERR_ABORT) p->stopped = utr; return; }
    if (utr->xfer_len >= sizeof p->now) {
        memcpy(&p->now, utr->buff, sizeof p->now);
        took(p);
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
    for (int i = 0; i < WIRED; ++i) if (!pads[i].device) {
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
// --- The Xbox 360's wireless receiver: four lines, each with a controller or nobody on it ---
// A line's controller says what kind it is as it joins, so a guitar is known to be one. What it sends is turned into
// what a wired pad would have sent; the frets are A B Y X and the left shoulder, the bar and the tilt the right stick.
enum { ASK_MS = 2000, GUITAR = 6, GUITAR_TOO = 7, BASS = 11, SHOWN = 40, KEEP_MS = 2500 };
void usb_says(const char* format, ...);
static void wireless_note(const char* what, int which, const u8* d, u32 n) { // the first things it says, as they came
    char hex[2 * 29 + 1];
    const u32 most = n < 29 ? n : 29;
    for (u32 i = 0; i < most; ++i) hex[2 * i] = "0123456789abcdef"[d[i] >> 4], hex[2 * i + 1] = "0123456789abcdef"[d[i] & 15];
    hex[2 * most] = 0;
    usb_says("receiver %s %d at %u ms: %s\n", what, which, (unsigned)GetTickCount(), n ? hex : "nothing");
}
// Its four lines for headsets are read as well, as Windows does, and what they say is of no use here.
static struct Ear { void* volatile device; UTR_T* in; int shown; } ears[4];
static void ear_arrived(UTR_T* utr) { // in the interrupt
    struct Ear* const e = utr->context;
    if (!e->device) return;
    if (utr->status < 0) { if (utr->status != USBH_ERR_ABORT) usb_says("receiver headset %d: gone wrong (%d)\n", (int)(e - ears) + 1, (int)utr->status); return; }
    if (e->shown < SHOWN) { ++e->shown; wireless_note("headset", (int)(e - ears) + 1, utr->buff, utr->xfer_len); }
    utr->xfer_len = 0;
    utr->bIsTransferDone = 0;
    usbh_int_xfer(utr);
}
static void ear_free(struct Ear* e) {
    UTR_T* const in = e->in;
    e->device = 0;
    e->in = 0;
    if (in && in->buff) usbh_free_mem(in->buff, 32);
    if (in) free_utr(in);
}
static int ear_came(IFACE_T* iface) {
    EP_INFO_T* const in = usbh_iface_find_ep(iface, 0, EP_ADDR_DIR_IN | EP_ATTR_TT_INT);
    struct Ear* e = 0;
    for (int i = 0; i < 4 && !e; ++i) if (!ears[i].device) e = &ears[i];
    if (!e || !in || in->wMaxPacketSize > 32) return USBH_ERR_NOT_MATCHED;
    e->shown = 0;
    e->in = alloc_utr(iface->udev);
    if (e->in) e->in->buff = usbh_alloc_mem(32);
    if (!e->in || !e->in->buff) { ear_free(e); return USBH_ERR_MEMORY_OUT; }
    e->in->context = e;
    e->in->ep = in;
    e->in->data_len = in->wMaxPacketSize;
    e->in->func = ear_arrived;
    iface->context = e;
    e->device = iface;
    usbh_int_xfer(e->in);
    return USBH_OK;
}
static void wireless_arrived(UTR_T* utr) { // in the interrupt
    struct Pad* const p = utr->context;
    const u8* d = utr->buff;
    const u32 n = utr->xfer_len;
    if (!p->device) return;
    if (utr->status < 0) { if (utr->status != USBH_ERR_ABORT) p->stopped = utr; return; }
    if (p->shown < SHOWN) { ++p->shown; wireless_note("line", (int)(p - pads) - WIRED + 1, d, n); }
    if (n >= 2 && (d[0] & 8)) {
        const int was = p->here;
        p->answered = 1;
        if (d[1] & 0x80) p->linked = 1;
        // Some receivers never announce one and go on saying nobody is there while it plays.
        p->here = (d[1] & 0x80) != 0 || (was && !p->linked && GetTickCount() - p->last < 6000);
        if (p->here) p->light |= !was;
        else { p->reports = 0; p->kind = 0; p->guitar = 0; p->down = p->pressed = 0; p->linked = 0; }
    } else if (n >= 26 && !d[0] && d[1] == 0x0f && d[3] == 0xf0) {
        p->kind = d[25] & 0x7f;
        p->guitar = p->kind == GUITAR || p->kind == GUITAR_TOO || p->kind == BASS;
    } else if (n >= 18 && !d[0] && d[1] == 1 && !d[4]) {
        const u8 *b = d + 4;
        xid_gamepad_in* g = &p->now;
        if (!p->here) p->here = p->light = 1;
        p->last = GetTickCount();
        g->dButtons = b[2];
        g->white = b[3] & 1 ? 255 : 0;
        g->black = b[3] & 2 ? 255 : 0;
        g->a = b[3] & 0x10 ? 255 : 0;
        g->b = b[3] & 0x20 ? 255 : 0;
        g->x = b[3] & 0x40 ? 255 : 0;
        g->y = b[3] & 0x80 ? 255 : 0;
        g->l = b[4];
        g->r = b[5];
        memcpy(&g->leftStickX, b + 6, 8); // both sticks, in the same order
        took(p);
    }
    utr->xfer_len = 0;
    utr->bIsTransferDone = 0;
    if (usbh_int_xfer(utr) != USBH_OK) p->stopped = utr;
}
static void wireless_sent(UTR_T* utr) { (void)utr; }
static void wireless_tell(struct Pad* p, const u8* what, unsigned n) {
    if (!p->out->bIsTransferDone) return;
    memset(p->out->buff, 0, 12);
    memcpy(p->out->buff, what, n);
    p->out->data_len = 12;
    p->out->xfer_len = 0;
    p->out->bIsTransferDone = 0;
    if (usbh_int_xfer(p->out) != USBH_OK) p->out->bIsTransferDone = 1;
}
static void wireless_say(struct Pad* p, const u8 what[4]) { // in its turn, after the one before has gone out
    for (int i = 0; i < 10 && p->device && !p->out->bIsTransferDone; ++i) Sleep(5);
    if (p->device) wireless_tell(p, what, 4);
}
static void wireless_free(struct Pad* p) {
    UTR_T* const both[2] = {p->in, p->out};
    p->device = 0;
    p->stopped = p->in = p->out = 0;
    for (int i = 0; i < 2; ++i) if (both[i]) {
        if (both[i]->buff) usbh_free_mem(both[i]->buff, 32);
        free_utr(both[i]);
    }
}
static int wireless_came(IFACE_T* iface) {
    const DESC_IF_T* is = iface->aif->ifd;
    say("pads: usb %04x:%04x part %d, class %02x %02x %02x\n", iface->udev->descriptor.idVendor, iface->udev->descriptor.idProduct,
        iface->if_num, is->bInterfaceClass, is->bInterfaceSubClass, is->bInterfaceProtocol);
    if (is->bInterfaceClass != 0xff || is->bInterfaceSubClass != 0x5d) return USBH_ERR_NOT_MATCHED;
    if (is->bInterfaceProtocol == 0x82) return ear_came(iface);
    if (is->bInterfaceProtocol != 0x81) return USBH_ERR_NOT_MATCHED;
    EP_INFO_T* const in = usbh_iface_find_ep(iface, 0, EP_ADDR_DIR_IN | EP_ATTR_TT_INT);
    EP_INFO_T* const out = usbh_iface_find_ep(iface, 0, EP_ADDR_DIR_OUT | EP_ATTR_TT_INT);
    struct Pad* p = 0;
    for (int i = WIRED; i < PADS && !p; ++i) if (!pads[i].device) p = &pads[i];
    if (!p || !in || !out || in->wMaxPacketSize > 32) return USBH_ERR_NOT_MATCHED;
    memset(p, 0, sizeof *p);
    p->socket = -1;
    p->in = alloc_utr(iface->udev);
    p->out = alloc_utr(iface->udev);
    if (p->in) p->in->buff = usbh_alloc_mem(32);
    if (p->out) p->out->buff = usbh_alloc_mem(32);
    if (!p->in || !p->out || !p->in->buff || !p->out->buff) { wireless_free(p); return USBH_ERR_MEMORY_OUT; }
    p->in->context = p->out->context = p;
    p->in->ep = in;
    p->out->ep = out;
    p->in->data_len = in->wMaxPacketSize;
    p->in->func = wireless_arrived;
    p->out->func = wireless_sent;
    p->out->bIsTransferDone = 1;
    iface->context = p;
    p->device = iface;
    if (usbh_int_xfer(p->in) != USBH_OK) p->stopped = p->in;
    return USBH_OK;
}
static void wireless_went(IFACE_T* iface) {
    struct Pad* const p = iface->context;
    if (!p) return;
    for (int i = 0; i < iface->aif->ifd->bNumEndpoints; ++i) iface->udev->hc_driver->quit_xfer(0, &iface->aif->ep[i]);
    if (iface->aif->ifd->bInterfaceProtocol == 0x82) { ear_free(iface->context); iface->context = 0; return; }
    say("pads: the wireless receiver's line is gone\n");
    wireless_free(p);
    p->reports = 0;
    iface->context = 0;
}
static UDEV_DRV_T wireless = {wireless_came, wireless_went, 0, 0};
static void wireless_look(struct Pad* p) { // ten times a second
    static const u8 who_is_there[] = {8, 0, 0x0f, 0xc0};
    if (!p->settled) { // the toolkit lets it wake the console, which nobody else does while it is in use: taken back, once
        IFACE_T* const line = p->device;
        u32 n = 0;
        p->settled = 1;
        if (!line->if_num) say("pads: the receiver is up at %u ms, takes %d mA (%d)\n", (unsigned)GetTickCount(), ((DESC_CONF_T*)line->udev->cfd_buff)->MaxPower * 2,
            (int)usbh_ctrl_xfer(line->udev, REQ_TYPE_OUT | REQ_TYPE_STD_DEV | REQ_TYPE_TO_DEV, USB_REQ_CLEAR_FEATURE, 1, 0, 0, 0, &n, 300));
    }
    if (p->here != p->told) {
        p->told = p->here;
        p->socket = -1;
        if (p->here) for (int s = 0, taken; s < 4 && p->socket < 0; ++s) { // the first player without one
            taken = 0;
            for (int i = 0; i < PADS; ++i) taken |= &pads[i] != p && pads[i].device && pads[i].socket == s;
            if (!taken) p->socket = s;
        }
        say(p->here ? "pads: a wireless one has joined, for player %d\n" : "pads: a wireless one has left\n", p->socket + 1);
    }
    if (p->kind != p->told_kind) {
        p->told_kind = p->kind;
        if (p->kind) say("pads: the wireless one for player %d is of kind %d%s\n", p->socket + 1, p->kind, p->guitar ? ", a guitar" : "");
    }
    // What Windows sends one that joins, in its order: ring dark, ring blinking, two questions, ring on its player; then,
    // for as long as it stays, who is there, how its battery is and its ring again. Some let go again without it.
    if (p->here) {
        const u8 at = (u8)(p->socket & 3);
        const u8 joining[][4] = {{0, 0, 8, 0x40}, {0, 0, 8, (u8)(0x42 + at)}, {0, 0, 2, 0x80}, {0, 0, 0, 0x40}, {0, 0, 8, (u8)(0x46 + at)}};
        const u8 staying[][4] = {{8, 0, 0x0f, 0xc0}, {0, 0, 0, 0x40}, {0, 0, 8, (u8)(0x46 + at)}};
        if (p->light) {
            p->light = p->kept = 0;
            for (int i = 0; i < 5; ++i) wireless_say(p, joining[i]);
        } else if (++p->kept >= KEEP_MS / 100) {
            p->kept = 0;
            for (int i = 0; i < 3; ++i) wireless_say(p, staying[i]);
        }
    } else if (!p->here && !p->answered && ++p->ask >= ASK_MS / 100) { // it tells of later ones by itself
        p->ask = 0;
        wireless_tell(p, who_is_there, sizeof who_is_there);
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
// The toolkit's own words about what it finds and why it gives something up. It may speak in the interrupt, so they
// wait here for the thread below to put them in the log.
static char words[2048];
static volatile unsigned worded;
void usb_says(const char* format, ...) {
    char text[160];
    va_list v;
    va_start(v, format);
    int n = vsnprintf(text, sizeof text, format, v);
    va_end(v);
    if (n > (int)sizeof text - 1) n = sizeof text - 1;
    const KIRQL level = KeRaiseIrqlToDpcLevel();
    if (n > 0 && worded + n < sizeof words) { memcpy(words + worded, text, n); worded += n; }
    KfLowerIrql(level);
}
static void words_out(void) {
    static char now[sizeof words];
    const KIRQL level = KeRaiseIrqlToDpcLevel();
    const unsigned n = worded;
    memcpy(now, words, n);
    worded = 0;
    KfLowerIrql(level);
    for (unsigned at = 0; at < n;) {
        unsigned to = at;
        while (to < n && now[to] != '\n') ++to;
        if (to > at) say("usb: %.*s\n", (int)(to - at), now + at);
        at = to + 1;
    }
}
// What is on the console's own four connectors, whether or not anything can be made of it.
static void connectors_look(void) {
    static const u8 socket_of[4] = {3, 4, 1, 2};
    static u32 before[4];
    for (int i = 0; i < 4; ++i) {
        const u32 now = ((volatile u32*)0xFED00054)[i] & 0x203; // there, in use, slow
        if (now != before[i]) say("pads: connector %d: %s%s%s\n", socket_of[i], now & 1 ? "something there" : "empty",
            now & 2 ? ", in use" : "", now & 0x200 ? ", slow" : "");
        before[i] = now;
    }
}
// One that was not ready to answer when the toolkit first asked is given up for good there: a controller without effect
// until it is pulled out. Whatever sits on a connector and is not known is asked again, as the toolkit would, a while later.
extern UDEV_T* g_udev_list;
extern HC_DRV_T ohci_driver;
enum { AGAIN_MS = 1500, AGAIN_TRIES = 8, SETTLE_MS = 800 };
// A receiver begun the moment it is there comes up and answers, and then never finds a controller; the makers of adapters
// give it 0.4 s first. So nothing new is begun until it has been there for a while.
static int connectors_settling(void) {
    static int there[4];
    int wait = 0;
    for (int i = 0; i < 4; ++i) {
        const u32 now = ((volatile u32*)0xFED00054)[i];
        const int fresh = (now & USBH_HcRhPortStatus_CSC_Msk) && (now & USBH_HcRhPortStatus_CCS_Msk);
        there[i] = fresh ? there[i] + 1 : 0;
        wait |= fresh && there[i] < SETTLE_MS / 100;
    }
    return wait;
}
static void connectors_again(void) {
    static int waited[4], tries[4];
    volatile u32* const status = (volatile u32*)0xFED00054;
    for (int i = 0; i < 4; ++i) {
        int known = 0;
        for (const UDEV_T* u = g_udev_list; u; u = u->next) known |= !u->parent && u->port_num == i + 1;
        if (!(status[i] & USBH_HcRhPortStatus_CCS_Msk)) { waited[i] = tries[i] = 0; continue; }
        if (known) { waited[i] = 0; continue; }
        if (status[i] & USBH_HcRhPortStatus_CSC_Msk || ++waited[i] < AGAIN_MS / 100 || tries[i] >= AGAIN_TRIES) continue;
        waited[i] = 0;
        ++tries[i];
        status[i] = USBH_HcRhPortStatus_PRS_Msk;
        for (int k = 0; k < 20 && (status[i] & USBH_HcRhPortStatus_PRS_Msk); ++k) Sleep(5);
        Sleep(10);
        const u32 now = status[i];
        if ((now & 3) != 3) continue;
        UDEV_T* const u = alloc_device();
        if (!u) continue;
        u->parent = 0;
        u->port_num = i + 1;
        u->speed = now & USBH_HcRhPortStatus_LSDA_Msk ? SPEED_LOW : SPEED_FULL;
        u->hc_driver = &ohci_driver;
        const int bad = connect_device(u);
        if (bad < 0) free_device(u);
        say("pads: connector %d asked again, %s\n", (i + 2) % 4 + 1, bad < 0 ? "no answer" : "it answers");
    }
}
static DWORD WINAPI pads_thread(LPVOID unused) { // looks for new ones; asking one what it is takes a while
    (void)unused;
    usbh_core_init();
    usbh_xid_init();
    usbh_register_driver(&wireless);
    usbh_install_xid_conn_callback(came, went);
    for (;; Sleep(100)) {
        connectors_look();
        if (connectors_settling()) continue;
        usbh_pooling_hubs(); // one pulled out is gone after this
        words_out();
        connectors_again();
        connectors_look();
        for (int i = 0; i < PADS; ++i) if (pads[i].device) {
            if (pads[i].stopped) again(&pads[i]);
            if (i >= WIRED) wireless_look(&pads[i]);
            if (pads[i].leaving) machine_go_home();
        }
    }
}
void pads_start(void) {
    const HANDLE t = CreateThread(0, 16 << 10, pads_thread, 0, 0, 0);
    if (!t) { say("pads: no thread\n"); return; }
    SetThreadPriority(t, THREAD_PRIORITY_HIGHEST);
}
static struct Pad* pad_of(int player) { // the first two sockets are the players'; the others serve one whose own is empty
    for (int s = player; s < 4; s += 2)
        for (int i = 0; i < PADS; ++i) if (pads[i].device && pads[i].reports && pads[i].socket == s) return &pads[i];
    return 0;
}
int machine_pad_there(int player) { return pad_of(player) != 0; }
int machine_pad(int player, u32* buttons, u8 sticks[4]) {
    struct Pad* const p = pad_of(player);
    if (!p) return 0;
    const xid_gamepad_in g = p->now;
    if (p->kind) goto known; // it said so itself
    const int still = abs(g.leftStickX) < 600 && abs(g.leftStickY) < 600 && !g.l && !g.r;
    if (!p->guitar) {
        p->resting = still && g.rightStickX < -32000 ? p->resting + 1 : 0;
        if (p->resting > 30) { p->guitar = 1; say("pads: socket %d is a guitar\n", p->socket + 1); }
    } else if (!still && (abs(g.leftStickX) > 16000 || g.l > 128 || g.r > 128)) { p->guitar = p->resting = 0; say("pads: socket %d is a gamepad\n", p->socket + 1); }
known:;
    const KIRQL level = KeRaiseIrqlToDpcLevel();
    *buttons = p->down | p->pressed; // one let go again already still counts once
    p->pressed = 0;
    KfLowerIrql(level);
    sticks[0] = sticks[1] = sticks[2] = 128;
    const int bar = p->guitar ? (g.rightStickX + 32768) / 512 : g.leftStickY > 0 ? g.leftStickY / 256 : 0; // 0 to 127
    sticks[3] = (u8)(128 - bar);
    return p->guitar ? 2 : 1;
}
