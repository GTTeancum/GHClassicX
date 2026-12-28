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
       PAD_UP = 0x1000, PAD_RIGHT = 0x2000, PAD_DOWN = 0x4000, PAD_LEFT = 0x8000, WIRED = CONFIG_XID_MAX_DEV, CABLED = WIRED + 4, PADS = CABLED + 4 }; // after the Xbox's own, a 360 receiver's four lines, then 360 ones on a cable
static struct Pad {
    void* volatile device; // the toolkit's, for one of the Xbox's own; for a 360's, its line
    int socket; // 0..3, as numbered on the console; a wireless one's is the player it is or would be
    xid_gamepad_in now;
    volatile u32 pressed, down; // since last read, and at the last report
    volatile u32 reports;
    UTR_T* volatile stopped; // a reading that went wrong and has to be asked for again
    volatile int leaving;
    int guitar, resting; // guitar: SAYS_SO, or PS2_ONE behind an adapter
    u32 left_since, left_gone; // a PS2 one: when its "left" went down, and since when it is up
    volatile int touched; // something was pressed without "left"
    // wireless: its two lines, what it said it is, and what is still to be told to it
    UTR_T *in, *out;
    volatile int here, kind, ask, light, answered, shown;
    int told, told_kind, settled, kept, opened;
    volatile u32 linked, last; // it was announced; when it last sent its buttons
} pads[PADS];

// An Xbox has no guitar kind of its own: a guitar comes through an adapter, as a gamepad. Its whammy bar, on the right
// stick, rests at the very end of its way, where nobody leaves a stick; and nothing ever comes from its left stick.
// A PS2 guitar is a PS2 gamepad to its adapter, and so to us. It holds "left" down at all times, which is how GH2 knew it on
// the PS2 too; its whammy bar is the left stick, from the middle up. Adapters differ in where they put the PS2's shoulder
// buttons, on the triggers or on black and white; a guitar has only the two of them, so either will do.
enum { SAYS_SO = 1, PS2_ONE = 2, LEFT_MS = 1000, LEFT_LATE_MS = 3000, LEFT_GONE_MS = 250 };
static u32 held(const struct Pad* p) {
    const xid_gamepad_in* g = &p->now;
    enum { PUSHED = 0x20, PULLED = 0x40 };
    u32 b = 0;
    if (g->dButtons & 1) b |= PAD_UP;
    if (g->dButtons & 2) b |= PAD_DOWN;
    if (g->dButtons & 0x10) b |= START;
    if (g->dButtons & 0x20) b |= SELECT;
    if (p->guitar == PS2_ONE) {
        if (g->r > PULLED || g->black > PUSHED) b |= R2; // green, red, yellow, blue, orange
        if (g->b > PUSHED) b |= CIRCLE;
        if (g->y > PUSHED) b |= TRIANGLE;
        if (g->a > PUSHED) b |= CROSS;
        if (g->x > PUSHED) b |= SQUARE;
        if (g->l > PULLED || g->white > PUSHED) b |= SELECT; // raised: star power
        return b;
    }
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
// To the dashboard at once. A gamepad: both triggers, Back and black, by the same measures as Perfect Dark X. A guitar: all five
// frets, which no song asks for, and Back; the button itself, as a raised guitar gives the game a SELECT too.
void machine_go_home(void); // xbox.c
static int leaves(const struct Pad* p, u32 b) { // b: what it holds, as held() has it
    enum { FRETS = R2 | CIRCLE | TRIANGLE | CROSS | SQUARE };
    const xid_gamepad_in* g = &p->now;
    if (!(g->dButtons & 0x20)) return 0;
    return p->guitar ? (b & FRETS) == FRETS : g->l > 157 && g->r > 157 && g->black > 32;
}
static void bar_moved(const struct Pad* p);
static void took(struct Pad* p) {
    ++p->reports;
    const u32 b = held(p);
    if (leaves(p, b)) p->leaving = 1;
    if (!p->guitar && b && !(b & PAD_LEFT)) p->touched = 1;
    if (p->reports > 1) p->pressed |= b & ~p->down; // what is held as it comes was not pressed: some rest that way
    p->down = b;
    bar_moved(p);
}
// --- Who plays ---
// The first one that somebody presses is player 1's, and the game hears no other. Where two play, a second may join: the
// only other one there, or else the first that is pressed. One that drops out has its place back as soon as it returns;
// until then anybody else may take it with a press. The game itself pauses a song while a player's is missing.
static struct Pad* volatile owner[2];
static int gone[2];
static u32 ids[PADS], had[2]; // which one it is, to know it again
static int usable(const struct Pad* p) { return p->device && p->reports; }
// Player 1's strum bar, for the log: every touch and every letting go, up (1) and down (2), as the guitar told of it.
enum { BAR = 64 };
static volatile struct { u32 ms, bits; } bar[BAR];
static volatile u32 bar_in;
static u32 bar_out;
static void bar_moved(const struct Pad* p) {
    static u32 was;
    if (!p->guitar || p != owner[0] || (p->now.dButtons & 3) == was) return;
    was = p->now.dButtons & 3;
    bar[bar_in % BAR].ms = GetTickCount();
    bar[bar_in % BAR].bits = was;
    ++bar_in;
}
int machine_bar(u32* ago, u32* bits) { // the next one, oldest first: how many ms ago, and what was touched from then on
    if (bar_in - bar_out > BAR) bar_out = bar_in - BAR;
    if (bar_in == bar_out) return 0;
    *ago = GetTickCount() - bar[bar_out % BAR].ms;
    *bits = bar[bar_out % BAR].bits;
    ++bar_out;
    return 1;
}
static int others(void) { // how many are there that nobody plays with
    int n = 0;
    for (int i = 0; i < PADS; ++i) n += usable(&pads[i]) && &pads[i] != owner[0] && &pads[i] != owner[1];
    return n;
}
static void guess(struct Pad* p) { // one that does not say what it is
    const xid_gamepad_in g = p->now;
    const u32 ms = GetTickCount();
    if (g.dButtons & 4) {
        if (!p->left_since) p->left_since = ms ? ms : 1;
        p->left_gone = 0;
        // At once for one that holds it from the start; one that was played without it may be a gamepad held that way.
        if (!p->guitar && ms - p->left_since > (p->touched ? LEFT_LATE_MS : LEFT_MS)) {
            p->guitar = PS2_ONE;
            say("pads: socket %d is a PS2 guitar\n", p->socket + 1);
        }
    } else {
        p->left_since = 0;
        if (p->guitar == PS2_ONE) {
            if (!p->left_gone) p->left_gone = ms ? ms : 1;
            if (ms - p->left_gone <= LEFT_GONE_MS) return; // one bad reading is no reason
            p->guitar = p->resting = 0;
            p->touched = 1;
            say("pads: socket %d is a gamepad\n", p->socket + 1);
        }
    }
    if (p->guitar == PS2_ONE) return;
    const int still = abs(g.leftStickX) < 600 && abs(g.leftStickY) < 600 && !g.l && !g.r;
    if (!p->guitar) {
        p->resting = still && g.rightStickX < -32000 ? p->resting + 1 : 0;
        if (p->resting > 30) { p->guitar = SAYS_SO; say("pads: socket %d is a guitar\n", p->socket + 1); }
    } else if (!still && (abs(g.leftStickX) > 16000 || g.l > 128 || g.r > 128)) { p->guitar = p->resting = 0; say("pads: socket %d is a gamepad\n", p->socket + 1); }
}
void machine_players(int two) { // once a picture, before the game reads them
    for (int i = 0; i < PADS; ++i) if (usable(&pads[i]) && !pads[i].kind) guess(&pads[i]);
    for (int n = 0; n < 2; ++n) if (owner[n] && !usable(owner[n])) {
        owner[n] = 0;
        gone[n] = 1;
        say("pads: player %d's dropped out\n", n + 1);
    }
    if (!two) { owner[1] = 0; gone[1] = 0; }
    for (int n = 0; n < 1 + !!two; ++n) {
        const int only = n && !gone[n] && owner[0] && others() == 1;
        for (int back = 1; back >= 0; --back) for (int i = 0; i < PADS && !owner[n]; ++i) {
            struct Pad* const p = &pads[i];
            if (!usable(p) || p == owner[!n] || !(back ? gone[n] && ids[i] == had[n] : only || p->pressed)) continue;
            owner[n] = p;
            gone[n] = 0;
            had[n] = ids[i];
            say("pads: player %d has the %s %d%s\n", n + 1, i < WIRED ? "one in socket" : i < CABLED ? "wireless one on line" : "360 one in socket",
                i < WIRED || i >= CABLED ? p->socket + 1 : i - WIRED + 1, back ? ", back again" : "");
        }
    }
    for (int i = 0; i < PADS; ++i) if (&pads[i] != owner[0] && &pads[i] != owner[1]) pads[i].pressed = 0;
}
static int number_of(const struct Pad* p) { // the light it shows: its player's, or whose it would be
    const struct Pad *const one = owner[0], *const other = owner[1];
    if (p == one) return 0;
    if (p == other) return 1;
    int n = 0;
    for (const struct Pad* q = pads;; ++q) {
        while ((n == 0 && one) || (n == 1 && other)) ++n;
        if (q >= p) return n & 3;
        if (usable(q) && q != one && q != other) ++n;
    }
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
static int socket_of(UDEV_T* u) {
    static const int at[5] = {0, 2, 3, 0, 1}; // the hub's numbers are not the console's
    const int built_in = (XboxHardwareInfo.Flags & XBOX_HW_FLAG_INTERNAL_USB_HUB) != 0;
    while (u) {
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
        p->socket = socket_of(d->iface->udev);
        ids[i] = 0x100 + p->socket;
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
enum { ASK_MS = 2000, GUITAR = 6, GUITAR_TOO = 7, BASS = 11, SHOWN = 120, OPEN_MS = 200 };
void usb_says(const char* format, ...);
static void wireless_note(const char* what, int which, const u8* d, u32 n) { // the first things it says, as they came
    char hex[2 * 29 + 1];
    const u32 most = n < 29 ? n : 29;
    for (u32 i = 0; i < most; ++i) hex[2 * i] = "0123456789abcdef"[d[i] >> 4], hex[2 * i + 1] = "0123456789abcdef"[d[i] & 15];
    hex[2 * most] = 0;
    usb_says("receiver %s %d at %u ms: %s\n", what, which, (unsigned)GetTickCount(), n ? hex : "nothing");
}
// Harmonix's guitars say 6, RedOctane's and Activision's 7. Frets, strum and bar are the same on all; raised, Harmonix's
// go to the end of the stick at once and the others as far as they are raised.
static int is_guitar(int kind) { return kind == GUITAR || kind == GUITAR_TOO || kind == BASS; }
static void pad_said(struct Pad* p, const u8* b) { // the same 14 bytes from every 360 controller
    xid_gamepad_in* const g = &p->now;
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
static void cabled_arrived(UTR_T* utr) { // in the interrupt
    struct Pad* const p = utr->context;
    if (!p->device) return;
    if (utr->status < 0) { if (utr->status != USBH_ERR_ABORT) p->stopped = utr; return; }
    if (p->shown < SHOWN) { ++p->shown; wireless_note("cable", (int)(p - pads) - CABLED + 1, utr->buff, utr->xfer_len); }
    if (utr->xfer_len >= 14 && !utr->buff[0] && utr->buff[1] >= 14) pad_said(p, utr->buff);
    utr->xfer_len = 0;
    utr->bIsTransferDone = 0;
    if (usbh_int_xfer(utr) != USBH_OK) p->stopped = utr;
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
        else { ids[p - pads] = 0x300 + (p - pads); p->reports = 0; p->kind = 0; p->guitar = 0; p->down = p->pressed = 0; p->linked = 0; }
    } else if (n >= 26 && !d[0] && d[1] == 0x0f && d[3] == 0xf0) {
        p->kind = d[25] & 0x7f;
        p->guitar = is_guitar(p->kind);
        memcpy(&ids[p - pads], d + 10, 4); // a number of its own
    } else if (n >= 18 && !d[0] && d[1] == 1 && !d[4]) {
        if (!p->here) p->here = p->light = 1;
        pad_said(p, d + 4);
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
    p->out->data_len = p < pads + CABLED ? 12 : n;
    p->out->xfer_len = 0;
    p->out->bIsTransferDone = 0;
    if (usbh_int_xfer(p->out) != USBH_OK) p->out->bIsTransferDone = 1;
}
static void wireless_say(struct Pad* p, const u8* what, unsigned n) { // in its turn, after the one before has gone out
    for (int i = 0; i < 10 && p->device && !p->out->bIsTransferDone; ++i) Sleep(5);
    if (p->device) wireless_tell(p, what, n);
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
static int kind_of(IFACE_T* iface) { // one on a cable says it behind its interface's description
    const u8* const all = iface->udev->cfd_buff;
    const u8* const it = (const u8*)iface->aif->ifd + iface->aif->ifd->bLength;
    const u32 at = it - all, end = all[2] | all[3] << 8;
    const u32 what = (u32)iface->udev->descriptor.idVendor << 16 | iface->udev->descriptor.idProduct;
    const int said = at + 5 <= end && it[0] >= 5 && it[1] == 0x21 ? it[4] & 0x7f : 0;
    return is_guitar(said) || (what != 0x14304748 && what != 0x1bad0002) ? said : GUITAR_TOO; // the X-plorer and Rock Band's first
}
static int wireless_came(IFACE_T* iface) { // or one on a cable
    const DESC_IF_T* is = iface->aif->ifd;
    say("pads: usb %04x:%04x part %d, class %02x %02x %02x\n", iface->udev->descriptor.idVendor, iface->udev->descriptor.idProduct,
        iface->if_num, is->bInterfaceClass, is->bInterfaceSubClass, is->bInterfaceProtocol);
    if (is->bInterfaceClass != 0xff || is->bInterfaceSubClass != 0x5d) return USBH_ERR_NOT_MATCHED;
    // The toolkit, once done here, lets whatever can wake the console do so, which others do only before they sleep.
    ((DESC_CONF_T*)iface->udev->cfd_buff)->bmAttributes &= ~0x20;
    const int cable = is->bInterfaceProtocol == 1;
    if (!cable && is->bInterfaceProtocol != 0x81) return USBH_ERR_NOT_MATCHED;
    EP_INFO_T* const in = usbh_iface_find_ep(iface, 0, EP_ADDR_DIR_IN | EP_ATTR_TT_INT);
    EP_INFO_T* const out = usbh_iface_find_ep(iface, 0, EP_ADDR_DIR_OUT | EP_ATTR_TT_INT);
    struct Pad* p = 0;
    for (int i = cable ? CABLED : WIRED; i < (cable ? PADS : CABLED) && !p; ++i) if (!pads[i].device) p = &pads[i];
    if (!p || !in || !out || in->wMaxPacketSize > 32) return USBH_ERR_NOT_MATCHED;
    memset(p, 0, sizeof *p);
    p->socket = -1;
    p->in = alloc_utr(iface->udev);
    p->out = alloc_utr(iface->udev);
    if (p->in) p->in->buff = usbh_alloc_mem(32);
    if (p->out) p->out->buff = usbh_alloc_mem(32);
    if (!p->in || !p->out || !p->in->buff || !p->out->buff) { wireless_free(p); return USBH_ERR_MEMORY_OUT; }
    p->in->context = p->out->context = p;
    ids[p - pads] = 0x300 + (p - pads); // until it says a better one
    p->in->ep = in;
    p->out->ep = out;
    p->in->data_len = in->wMaxPacketSize;
    p->in->func = cable ? cabled_arrived : wireless_arrived;
    p->out->func = wireless_sent;
    p->out->bIsTransferDone = 1;
    iface->context = p;
    if (cable) {
        p->socket = socket_of(iface->udev);
        ids[p - pads] = 0x200 + p->socket;
        p->kind = kind_of(iface);
        p->guitar = is_guitar(p->kind);
        p->here = 1;
    }
    p->device = iface;
    if (usbh_int_xfer(p->in) != USBH_OK) p->stopped = p->in;
    return USBH_OK;
}
static void wireless_went(IFACE_T* iface) {
    struct Pad* const p = iface->context;
    if (!p) return;
    for (int i = 0; i < iface->aif->ifd->bNumEndpoints; ++i) iface->udev->hc_driver->quit_xfer(0, &iface->aif->ep[i]);
    say(p < pads + CABLED ? "pads: the wireless receiver's line is gone\n" : "pads: the 360 one on a cable is gone\n");
    wireless_free(p);
    p->reports = 0;
    iface->context = 0;
}
static void cabled_look(struct Pad* p) { // ten times a second
    IFACE_T* const line = p->device;
    const int n = number_of(p) + 1;
    if (p->light != n) {
        const u8 light[3] = {1, 3, (u8)(5 + n)};
        p->light = n;
        wireless_say(p, light, 3);
    }
    if (p->settled) return;
    p->settled = 1;
    say("pads: a 360 one on a cable, of kind %d%s, in socket %d\n", p->kind, p->guitar ? ", a guitar" : "", p->socket + 1);
    // Some makers' send nothing until they have been asked this; what they answer does not matter (Linux).
    u32 got;
    u8* const answer = usbh_alloc_mem(32);
    if (answer) {
        usbh_ctrl_xfer(line->udev, 0xc1, 1, 0x100, 0, 20, answer, &got, 25);
        usbh_free_mem(answer, 32);
    }
}
static UDEV_DRV_T wireless = {wireless_came, wireless_went, 0, 0};
static void wireless_look(struct Pad* p) { // ten times a second
    static const u8 who_is_there[] = {8, 0, 0x0f, 0xc0};
    if (!p->settled) {
        IFACE_T* const line = p->device;
        p->settled = 1;
        if (!line->if_num) say("pads: the receiver is up at %u ms\n", (unsigned)GetTickCount());
    }
    if (p->here != p->told) {
        p->told = p->here;
        p->socket = number_of(p);
        say("pads: a wireless one has %s line %d at %u ms\n", p->here ? "joined" : "left", (int)(p - pads) - WIRED + 1, (unsigned)GetTickCount());
    }
    if (p->kind != p->told_kind) {
        p->told_kind = p->kind;
        if (p->kind) say("pads: the wireless one on line %d is of kind %d%s\n", (int)(p - pads) - WIRED + 1, p->kind, p->guitar ? ", a guitar" : "");
    }
    // One that joins is told which light of its ring to show and nothing else, as Linux does. Everything Windows says was
    // sent once, five messages in a row, and the guitar was gone again a second later.
    if (p->here) {
        const int n = number_of(p);
        const u8 light[4] = {0, 0, 8, (u8)(0x42 + n)};
        if (p->light || n != p->socket) { p->light = p->kept = 0; p->socket = n; wireless_say(p, light, 4); }
    } else if (!p->answered) {
        if (++p->ask >= ASK_MS / 100) { p->ask = 0; wireless_tell(p, who_is_there, sizeof who_is_there); }
    } else if (++p->kept >= OPEN_MS / 100) { // it tells of one that joins by itself, but this receiver (045e:0719) often lets
        // none join a line that has not been told its rumble is on and which light of the ring is its own (OGX-Mini's finding)
        const u8 line = (u8)(p - pads - WIRED);
        const u8 open[][4] = {{0, 0, 8, 1}, {0, 0, 8, (u8)(0x46 + line)}};
        p->kept = 0;
        for (int i = 0; i < 2; ++i) wireless_say(p, open[i], 4);
        if (!p->opened++) say("pads: the receiver's line %d is open for one to join\n", line + 1);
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
// Others hold a connector's reset for 50 ms, one of 10 after another; the toolkit's is a single one. A receiver that was
// at work when the last program ended did not answer after that.
static int long_reset(int port) {
    volatile u32* const status = (volatile u32*)0xFED00054 + port;
    const DWORD from = GetTickCount();
    do {
        if (!(*status & USBH_HcRhPortStatus_CCS_Msk)) return USBH_ERR_DISCONNECTED;
        *status = USBH_HcRhPortStatus_PRS_Msk;
        for (int k = 0; k < 40 && (*status & USBH_HcRhPortStatus_PRS_Msk); ++k) Sleep(1);
        *status = USBH_HcRhPortStatus_PRSC_Msk;
    } while (GetTickCount() - from < 50);
    return *status & USBH_HcRhPortStatus_PES_Msk ? USBH_OK : USBH_ERR_PORT_RESET;
}
// --- For finding out what a receiver wants: the computer on the network writes here and the thread below does it ---
volatile struct { u32 what, a, b; int answer; u8 data[64]; } asked;
static int quiet, tries[4]; // quiet: nothing is read, told or begun by itself
static void lines_stop(void) {
    quiet = 1;
    for (int i = WIRED; i < CABLED; ++i) if (pads[i].device) {
        IFACE_T* const line = pads[i].device;
        for (int e = 0; e < line->aif->ifd->bNumEndpoints; ++e) line->udev->hc_driver->quit_xfer(0, &line->aif->ep[e]);
        pads[i].stopped = 0;
        pads[i].out->bIsTransferDone = 1;
    }
}
static void lines_read(void) {
    quiet = 0;
    for (int i = WIRED; i < CABLED; ++i) if (pads[i].device) {
        UTR_T* const in = pads[i].in;
        pads[i].stopped = 0;
        pads[i].here = pads[i].answered = pads[i].shown = pads[i].opened = 0;
        in->xfer_len = in->bIsTransferDone = 0;
        if (usbh_int_xfer(in) != USBH_OK) pads[i].stopped = in;
    }
}
static void do_asked(void) {
    volatile u32* const status = (volatile u32*)0xFED00054;
    IFACE_T* const line = pads[WIRED].device;
    UDEV_T* const receiver = line ? line->udev : 0;
    const u32 a = asked.a, b = asked.b;
    u32 got = 0;
    int answer = -1;
    switch (asked.what) {
    case 0: return;
    case 1: // a request to the receiver itself
        if (receiver && b >> 16 <= sizeof asked.data) {
            u8* const there = usbh_alloc_mem(sizeof asked.data); // where the USB chip can reach it
            if (!there) break;
            memcpy(there, (void*)asked.data, sizeof asked.data);
            answer = usbh_ctrl_xfer(receiver, (u8)a, (u8)(a >> 8), (u16)(a >> 16), (u16)b, (u16)(b >> 16), there, &got, 500);
            memcpy((void*)asked.data, there, sizeof asked.data);
            usbh_free_mem(there, sizeof asked.data);
        }
        if (!answer) answer = got;
        break;
    case 2: lines_stop(); answer = 0; break;
    case 3: lines_read(); answer = 0; break;
    case 4: // forgotten, and its connector shut
        quiet = 1;
        if (receiver) { disconnect_device(receiver); answer = 0; }
        if (a < 4) status[a] = USBH_HcRhPortStatus_CCS_Msk;
        break;
    case 5: quiet = 0; memset(tries, 0, sizeof tries); answer = 0; break; // found again
    case 6: if (a < 4) { status[a] = b; answer = status[a]; } break;
    case 7: if (a < 4 && pads[WIRED + a].device) { wireless_tell(&pads[WIRED + a], (const u8*)asked.data, 12); answer = 0; } break;
    case 8: if (a < 4) answer = long_reset(a); break;
    }
    usb_says("asked %u %x %x: %d at %u ms\n", asked.what, a, b, answer, (unsigned)GetTickCount());
    asked.answer = answer;
    asked.what = 0;
}
static void connectors_again(void) {
    static int waited[4];
    volatile u32* const status = (volatile u32*)0xFED00054;
    for (int i = 0; i < 4; ++i) {
        int known = 0;
        for (const UDEV_T* u = g_udev_list; u; u = u->next) known |= !u->parent && u->port_num == i + 1;
        if (!(status[i] & USBH_HcRhPortStatus_CCS_Msk)) { waited[i] = tries[i] = 0; continue; }
        if (known) { waited[i] = 0; continue; }
        if (status[i] & USBH_HcRhPortStatus_CSC_Msk || ++waited[i] < AGAIN_MS / 100 || tries[i] >= AGAIN_TRIES) continue;
        waited[i] = 0;
        ++tries[i];
        long_reset(i);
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
    *(volatile u32*)0xFED00014 = 1u << 31; // no interrupts, and everything on the connectors is reset for as long as others do
    *(volatile u32*)0xFED00004 = 0;
    Sleep(60);
    usbh_core_init();
    // The console's USB clock is slow by 0.06 %: with the 12000 bits a frame of the standard, which the toolkit sets, there
    // are 999.4 frames a second, further off than USB allows. The console's own programs set 11993, which gives 1000.0.
    enum { FRAME = 11992, MOST = (FRAME - 210) * 6 / 7 };
    *(volatile u32*)0xFED00034 = (~*(volatile u32*)0xFED00034 & 1u << 31) | MOST << 16 | FRAME;
    *(volatile u32*)0xFED00040 = FRAME * 9 / 10;
    ohci_driver.rthub_port_reset = long_reset;
    usbh_xid_init();
    usbh_register_driver(&wireless);
    usbh_install_xid_conn_callback(came, went);
    for (;; Sleep(100)) {
        connectors_look();
        do_asked();
        if (connectors_settling()) continue;
        usbh_pooling_hubs(); // one pulled out is gone after this
        words_out();
        if (quiet) continue;
        connectors_again();
        connectors_look();
        for (int i = 0; i < PADS; ++i) if (pads[i].device) {
            if (pads[i].stopped) again(&pads[i]);
            if (i >= CABLED) cabled_look(&pads[i]);
            else if (i >= WIRED) wireless_look(&pads[i]);
            if (pads[i].leaving && (&pads[i] == owner[0] || &pads[i] == owner[1] || !owner[0])) machine_go_home();
            pads[i].leaving = 0;
        }
    }
}
void pads_start(void) {
    const HANDLE t = CreateThread(0, 16 << 10, pads_thread, 0, 0, 0);
    if (!t) { say("pads: no thread\n"); return; }
    SetThreadPriority(t, THREAD_PRIORITY_HIGHEST);
}
int machine_pad_there(int player) { return owner[player] || (!gone[player] && (!player || others())); }
int machine_pad(int player, u32* buttons, u8 sticks[4]) {
    struct Pad* const p = owner[player];
    if (!p) return 0;
    const xid_gamepad_in g = p->now;
    const KIRQL level = KeRaiseIrqlToDpcLevel();
    *buttons = p->down | p->pressed; // one let go again already still counts once
    p->pressed = 0;
    KfLowerIrql(level);
    sticks[0] = sticks[1] = sticks[2] = 128;
    const int bar = p->guitar == SAYS_SO ? (g.rightStickX + 32768) / 512 : g.leftStickY > 0 ? g.leftStickY / 256 : 0; // 0 to 127
    sticks[3] = (u8)(128 - bar);
    return p->guitar ? 2 : 1;
}
