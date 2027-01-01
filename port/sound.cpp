// Harmonix's sound program from the PS2's second processor, over the voice
// model in src/synth. Every 5 ms of played sound it feeds streams, starts and
// stops voices and answers the game. The numbers are the original's own.
#include "synth/adpcm.h"
#include "synth/fixed.h"
#include "synth/spu.h"
#include <math.h>
#include <stdlib.h>
#include <new>
#include "sound.h" // last: it renames memcpy and its like

using namespace gh2::synth;
namespace {
constexpr unsigned TICK = Spu::kRate / 200, VOICES = Spu::kVoices, BLOCK = 0x800, RING = 0x4000, LOW = 0x2000, HEAP = 0x5010;
constexpr int FULL = 0x7fff, ONE = 1000, CHANNELS = 15, STREAMS = 4, SAMPLES = 256;
enum { DATA, END, READY, POSITION, SLIP, PROGRESS = 9, DONE = 11, UPLOADED = 13, TERMINATED = 14 };
enum State { Priming, Primed, Playing, Paused, Starved, Ended };
enum StreamState { SPriming, SReady, SPlaying, SPaused, SEnded };

struct Channel {
    u32 rate, blocks, base, next, laps, read_at, padded, target;
    bool slip, fx, end;
    State state;
    s16 volume, pan;
    int core, speed, slip_speed, main, reference, link, slip_offset;
    u16 adsr1, adsr2;
    u8* ring;
    u32 head, held;
};
struct Stream { u32 id; bool used, requested; StreamState state; unsigned count; Channel ch[CHANNELS]; u32 first[CHANNELS], span[CHANNELS]; };
struct Sample { u32 id; bool used; u32 address, rate, offset; s16 volume, pan; int speed, core, voice; u16 adsr1, adsr2; };
struct Voice { s16 volume, pan; u16 pitch; bool paused, on, off; };
struct Answer { u32 command; u8 size; u32 words[3]; };

Spu* spu;
Stream streams[STREAMS];
Sample samples[SAMPLES];
Voice voices[VOICES];
u8 free_voices[VOICES];
unsigned free_count;
bool block_used[1024];
unsigned block_count;
bool on_core1, uploaded, terminate;
u32 slip_ms, upload_at, to_tick;
int data_stream = -1, data_channel = -1;
Answer answers[512];
unsigned first_answer, answer_count, lost;
int curve[255];
struct Place { u64 frame; u32 stream; float line; } places[32]; // of late, where each stream was at which frame
unsigned place_count;
u64 rendered; // frames

u32 word(const u8* p, unsigned at) { u32 v; memcpy(&v, p + at, 4); return v; }
s16 half(const u8* p, unsigned at) { s16 v; memcpy(&v, p + at, 2); return v; }

// Positions repeat every tick, and only the newest matters.
void answer(u32 command, unsigned n, u32 a = 0, u32 b = 0, u32 c = 0) {
    if (command == POSITION || command == SLIP || command == PROGRESS)
        for (unsigned i = 0; i < answer_count; ++i) {
            Answer& o = answers[(first_answer + i) % 512];
            if (o.command == command && o.words[0] == a && (command != SLIP || o.words[1] == b)) { o.words[1] = b; o.words[2] = c; return; }
        }
    if (answer_count == 512) { ++lost; return; }
    answers[(first_answer + answer_count++) % 512] = {command, u8(n * 4), {a, b, c}};
}
int gain(int volume, int p) {
    const int x = wrap(p, 1016), q = x / 254, r = x % 254;
    const int g = q == 0 ? curve[r] : q == 1 ? curve[254 - r] : q == 2 ? -curve[r] : -curve[254 - r];
    return s16((g * volume + 127) / 255);
}
u16 pitch_for(u32 rate, int speed) { return u16(int(u64(rate) * Spu::kPitchOne / Spu::kRate) * speed / ONE); }

int take_voice(int core) {
    if (core < 0 && on_core1) core = 1;
    for (unsigned i = 0; i < free_count; ++i) if (core < 0 || free_voices[i] / int(Spu::kVoicesPerCore) == core) {
        const int v = free_voices[i];
        memmove(free_voices + i, free_voices + i + 1, --free_count - i);
        voices[v].volume = voices[v].pan = 0;
        voices[v].pitch = 0;
        voices[v].paused = false;
        return v;
    }
    return -1;
}
void give_voice(int v) {
    if (v < 0) return;
    if (voices[v].on) voices[v].on = false;
    else voices[v].off = true;
    if (free_count < VOICES) free_voices[free_count++] = u8(v);
}
void set_volume(int v, s16 volume, s16 pan) {
    voices[v].volume = volume;
    voices[v].pan = pan;
    if (!voices[v].paused) spu->setVolume(v, u16(gain(volume, pan + 0x17d)) >> 1, u16(gain(volume, pan + 0x7f)) >> 1);
}
void set_pitch(int v, u16 pitch) { voices[v].pitch = pitch; if (!voices[v].paused) spu->setPitch(v, pitch); }
void pause(int v) { voices[v].paused = true; spu->setVolume(v, 0, 0); spu->setPitch(v, 0); }
void resume(int v) { voices[v].paused = false; spu->setPitch(v, voices[v].pitch); }

Stream* stream(u32 id) { for (Stream& s : streams) if (s.used && s.id == id) return &s; return nullptr; }
Sample* sample(u32 id) { for (Sample& s : samples) if (s.used && s.id == id) return &s; return nullptr; }

void set_speed(Channel& c, int speed) {
    c.speed = speed;
    if (c.state != Playing) return;
    if (c.main >= 0) set_pitch(c.main, pitch_for(c.rate, c.speed * c.slip_speed / ONE));
    if (c.slip && c.reference >= 0) set_pitch(c.reference, pitch_for(c.rate, c.speed));
}
int key(Channel& c, u32 address) {
    const int v = take_voice(c.core);
    if (v < 0) return -1;
    set_volume(v, c.volume, c.pan);
    set_pitch(v, pitch_for(c.rate, c.speed));
    spu->setAdsr(v, c.adsr1, c.adsr2);
    spu->setStart(v, address);
    spu->setReverbSend(v, c.fx);
    return v;
}
void play(Channel& c) {
    if (c.state == Primed) {
        c.state = Playing;
        c.reference = key(c, c.base);
        c.main = c.slip ? -1 : c.reference;
        if (c.slip && c.reference >= 0) set_volume(c.reference, 0, 0);
        c.read_at = c.base;
        if (c.reference >= 0) voices[c.reference].on = true;
    } else if (c.state == Paused) {
        c.state = Playing;
        if (c.main >= 0) {
            resume(c.main);
            set_volume(c.main, c.volume, c.pan);
            set_pitch(c.main, pitch_for(c.rate, c.speed * c.slip_speed / ONE));
            spu->setReverbSend(c.main, c.fx);
        }
        if (c.slip && c.reference >= 0) {
            resume(c.reference);
            set_volume(c.reference, 0, 0);
            set_pitch(c.reference, pitch_for(c.rate, c.speed));
        }
    }
}
void hold(Channel& c) {
    if (c.state != Playing && c.state != Starved) return;
    c.state = Paused;
    if (c.main >= 0) pause(c.main);
    if (c.reference >= 0 && c.reference != c.main) pause(c.reference);
}
void slip_to(Stream& s, Channel& c, int offset) {
    if (c.state != Playing) return;
    give_voice(c.main);
    c.main = -1;
    if (!c.slip) c.reference = -1;
    const u32 from = c.read_at / 16 * 16;
    if (from < c.base || from >= c.base + c.blocks * BLOCK) return;
    c.target = wrap(c.link >= 0 ? int(s.ch[c.link].target) : int(from - c.base) + adpcmBytes(offset), int(c.blocks * BLOCK));
    c.main = key(c, c.base + c.target);
    if (c.main < 0) return;
    spu->setLoop(c.main, c.base);
    voices[c.main].on = true;
    if (!c.slip) c.reference = c.main;
}
void starve(Channel& c) {
    c.state = Starved;
    if (c.main >= 0) spu->setPitch(c.main, 0);
    if (c.reference >= 0) spu->setPitch(c.reference, 0);
}
void transfer(Channel& c) {
    u8 b[BLOCK];
    const u32 take = c.held < BLOCK ? c.held : BLOCK;
    const u32 part = RING - c.head < take ? RING - c.head : take;
    memcpy(b, c.ring + c.head, part);
    memcpy(b + part, c.ring, take - part);
    c.head = (c.head + take) % RING;
    c.held -= take;
    if (take < BLOCK) {
        for (u32 i = take; i < BLOCK; ++i) b[i] = i % 16 == 1 ? kAdpcmRepeat : 0;
        ++c.padded;
    }
    if (c.next == c.blocks - 1) b[BLOCK - 15] |= kAdpcmLoopEnd;
    if (c.next == 0) b[1] |= kAdpcmLoopStart;
    spu->write(c.base + c.next * BLOCK, b, BLOCK);
    c.next = (c.next + 1) % c.blocks;
}
void service(Channel& c) {
    if (!c.blocks || !c.base) return;
    if (c.state == Priming) {
        while (c.state == Priming && (c.held >= BLOCK || c.end)) { transfer(c); if (!c.next) c.state = Primed; }
        return;
    }
    if (c.state != Playing || c.reference < 0 || voices[c.reference].on) return;
    for (;;) {
        c.read_at = spu->nextAddress(c.reference);
        const u32 playing = (c.read_at - c.base) / BLOCK % c.blocks;
        if ((playing + c.blocks - c.next) % c.blocks < c.blocks / 2) return;
        if (c.held < BLOCK && !c.end) return starve(c);
        if ((c.next + c.blocks / 2) % c.blocks == 0) ++c.laps;
        transfer(c);
        if (c.padded >= c.blocks) { c.state = Ended; return; }
    }
}
template <class F> bool all(const Stream& s, F f) { for (unsigned i = 0; i < s.count; ++i) if (!f(s.ch[i])) return false; return true; }
void tick(Stream& s) {
    if (all(s, [](const Channel& c) { return c.state != Starved || c.held >= LOW || c.end; }))
        for (unsigned i = 0; i < s.count; ++i) if (s.ch[i].state == Starved) {
            Channel& c = s.ch[i];
            c.state = Playing;
            set_speed(c, c.speed);
            if (c.main >= 0) set_volume(c.main, c.volume, c.pan);
        }
    for (unsigned i = 0; i < s.count; ++i) service(s.ch[i]);
    if (!all(s, [](const Channel& c) { return c.state != Starved; }))
        for (unsigned i = 0; i < s.count; ++i) if (s.ch[i].state == Playing) starve(s.ch[i]);
    if (s.state == SPriming && all(s, [](const Channel& c) { return c.state == Primed; })) { s.state = SReady; answer(READY, 1, s.id); }
    if (s.state != SEnded && s.count && all(s, [](const Channel& c) { return c.state == Ended; })) { s.state = SEnded; answer(END, 1, s.id); }
    if (s.state <= SPaused && !s.requested && !all(s, [](const Channel& c) { return c.state == Ended || c.held >= LOW; })) {
        for (unsigned i = 0; i < s.count; ++i) if (s.ch[i].state != Ended && s.ch[i].held < RING) answer(DATA, 3, s.id, i, RING - s.ch[i].held);
        s.requested = true;
    }
    if (s.state < SReady || s.state > SPaused) return;
    const Channel& c = s.ch[0];
    if (!s.count || c.state != Ended) {
        const u32 lines = c.blocks * (BLOCK / 16);
        s32 at = s32(c.read_at - c.base) / 16;
        if (at < 0 || at > s32(lines)) at = 0;
        const u32 place = !s.count || c.reference < 0 ? 0 : c.laps * lines + at;
        answer(POSITION, 2, s.id, place);
        if (s.state == SPlaying && c.state == Playing) places[place_count++ % 32] = {rendered, s.id, float(place)};
    }
    for (unsigned i = 0; i < s.count; ++i) {
        Channel& d = s.ch[i];
        if (!d.slip || d.main < 0 || d.reference < 0) continue;
        const int ring = d.blocks * BLOCK;
        const u32 heard = spu->nextAddress(d.main);
        if (heard >= d.base && heard < d.base + ring) {
            int off = int(heard) - int(spu->nextAddress(d.reference));
            d.slip_offset = adpcmSamples(off > ring / 2 ? off - ring : off < -ring / 2 ? off + ring : off);
        }
        answer(SLIP, 3, s.id, i, d.slip_offset);
    }
}
void stop(Sample& s) { give_voice(s.voice); s.voice = -1; }
void start(Sample& s) {
    stop(s);
    s.voice = take_voice(s.core);
    if (s.voice < 0) return;
    set_volume(s.voice, s.volume, s.pan);
    set_pitch(s.voice, pitch_for(s.rate, s.speed));
    spu->setAdsr(s.voice, s.adsr1, s.adsr2);
    spu->setStart(s.voice, s.address + s.offset);
    spu->setReverbSend(s.voice, s.core != -1);
    voices[s.voice].on = true;
}
void all_voices_free() { free_count = 0; for (unsigned v = 0; v < VOICES; ++v) { free_voices[free_count++] = u8(v); voices[v].on = voices[v].off = false; } }
void drop_stream(Stream& s) {
    for (unsigned i = 0; i < s.count; ++i) {
        free(s.ch[i].ring);
        for (u32 b = 0; b < s.span[i]; ++b) block_used[s.first[i] + b] = false;
    }
    s.used = false;
}
void tick() {
    if (terminate) {
        terminate = false;
        for (Stream& s : streams) if (s.used) drop_stream(s);
        for (Sample& s : samples) s.used = false;
        for (unsigned v = 0; v < VOICES; ++v) spu->keyOff(v);
        all_voices_free();
        answer(TERMINATED, 0);
    }
    for (Stream& s : streams) if (s.used) tick(s);
    if (uploaded) { uploaded = false; answer(UPLOADED, 0); }
    for (Sample& s : samples) if (s.used && s.voice >= 0) {
        const int v = s.voice;
        if (voices[v].on || !spu->ended(v) || spu->envelope(v)) { answer(PROGRESS, 2, s.id, spu->nextAddress(v) - s.address); continue; }
        stop(s);
        answer(DONE, 1, s.id);
    }
    for (unsigned v = 0; v < VOICES; ++v) { // a voice let go and taken again starts a tick later
        const bool off = voices[v].off;
        if (off) spu->keyOff(v);
        if (voices[v].on && !off) { spu->keyOn(v); voices[v].on = false; }
        voices[v].off = false;
    }
}
void open_stream(const u8* d) {
    if (stream(word(d, 0))) return;
    Stream* s = nullptr;
    for (Stream& t : streams) if (!t.used) { s = &t; break; }
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->used = true;
    s->id = word(d, 0);
    s->count = u16(half(d, 4)) < CHANNELS ? u16(half(d, 4)) : CHANNELS;
    for (unsigned i = 0; i < s->count; ++i) {
        Channel& c = s->ch[i];
        c.rate = word(d, 8 + i * 4);
        c.slip = d[0x44 + i] != 0;
        c.volume = FULL;
        c.core = c.main = c.reference = c.link = -1;
        c.speed = c.slip_speed = ONE;
        c.adsr1 = 0x8f1f;
        c.adsr2 = 0x03c7;
        c.ring = static_cast<u8*>(sound_memory(RING, 0));
        c.blocks = c.slip ? 2 * (slip_ms * c.rate / 1000 / 512 / 7) + 4 : 2;
        for (u32 b = 0, run = 0; b < block_count; ++b) {
            run = block_used[b] ? 0 : run + 1;
            if (run < c.blocks) continue;
            s->first[i] = b + 1 - run;
            s->span[i] = run;
            for (u32 k = 0; k < run; ++k) block_used[s->first[i] + k] = true;
            c.base = HEAP + s->first[i] * BLOCK;
            break;
        }
    }
}
void stream_command(u32 command, const u8* d, u32 size) {
    if (command == 0x190) return open_stream(d);
    if (command == 0x198) { data_stream = int(word(d, 0)); data_channel = u16(half(d, 4)); return; }
    if (command == 0x199) {
        Stream* s = data_stream >= 0 ? stream(data_stream) : nullptr;
        const unsigned at = data_channel;
        data_stream = data_channel = -1;
        if (!s || at >= s->count) return;
        Channel& c = s->ch[at];
        if (c.held + size > RING) return;
        for (u32 i = 0; i < size; ++i) {
            u8 b = d[i];
            if (i % 16 == 1) { if (b & 0x80) c.end = true; b = kAdpcmRepeat; }
            c.ring[(c.head + c.held++) % RING] = b;
        }
        return;
    }
    Stream* s = stream(word(d, 0));
    if (!s) return;
    switch (command) {
    case 0x192: for (unsigned i = 0; i < s->count; ++i) play(s->ch[i]); s->state = SPlaying; return;
    case 0x193: for (unsigned i = 0; i < s->count; ++i) hold(s->ch[i]); s->state = SPaused; return;
    case 0x194:
        for (unsigned i = 0; i < s->count; ++i) { give_voice(s->ch[i].main); if (s->ch[i].slip) give_voice(s->ch[i].reference); }
        drop_stream(*s);
        return;
    case 0x197: for (unsigned i = 0; i < s->count; ++i) set_speed(s->ch[i], half(d, 4)); return;
    case 0x19a: s->requested = false; return;
    case 0x19e: if (word(d, 4) < s->count && word(d, 8) < s->count) s->ch[word(d, 8)].link = word(d, 4); return;
    }
    const u32 at = command == 0x19c || command == 0x19d ? word(d, 4) : u16(half(d, 4));
    if (at >= s->count) return;
    Channel& c = s->ch[at];
    switch (command) {
    case 0x191: c.core = half(d, 6); break;
    case 0x195:
        c.volume = half(d, 6);
        c.pan = half(d, 8);
        if (c.state == Playing && c.main >= 0) set_volume(c.main, c.volume, c.pan);
        break;
    case 0x196:
        c.fx = half(d, 6) != 0;
        if (c.state == Playing && c.main >= 0) spu->setReverbSend(c.main, c.fx);
        break;
    case 0x19b: slip_to(*s, c, int(word(d, 8))); break;
    case 0x19c: if (!c.slip) c.reference = -1; give_voice(c.main); c.main = -1; break;
    case 0x19d: c.slip_speed = int(word(d, 8)); set_speed(c, c.speed); break;
    case 0x19f:
        c.adsr1 = half(d, 6);
        c.adsr2 = half(d, 8);
        if (c.main >= 0) spu->setAdsr(c.main, c.adsr1, c.adsr2);
        break;
    }
}
void sample_command(u32 command, const u8* d) {
    Sample* s = sample(word(d, 0));
    if (command == 0x2bc) {
        if (s) stop(*s);
        else for (Sample& t : samples) if (!t.used) { s = &t; break; }
        if (!s) { ++lost; return; }
        *s = {word(d, 0), true, word(d, 4), word(d, 8), 0, FULL, 0, ONE, -1, -1, 0x8f1f, 0x03c7};
        return;
    }
    if (!s) return;
    switch (command) {
    case 0x2bd: stop(*s); s->used = false; break;
    case 0x2be: start(*s); break;
    case 0x2bf: stop(*s); break;
    case 0x2c0:
        if (s->voice < 0) break;
        if (word(d, 4)) pause(s->voice);
        else { resume(s->voice); set_volume(s->voice, s->volume, s->pan); }
        break;
    case 0x2c1: s->volume = half(d, 4); s->pan = half(d, 6); if (s->voice >= 0) set_volume(s->voice, s->volume, s->pan); break;
    case 0x2c2: s->speed = int(word(d, 4)); if (s->voice >= 0) set_pitch(s->voice, pitch_for(s->rate, s->speed)); break;
    case 0x2c3: s->adsr1 = half(d, 4); s->adsr2 = half(d, 6); if (s->voice >= 0) spu->setAdsr(s->voice, s->adsr1, s->adsr2); break;
    case 0x2c4: s->core = int(word(d, 4)); break;
    case 0x2c5: s->offset = word(d, 4) / 16 * 16; break;
    }
}
struct Lock { Lock() { machine_lock(); } ~Lock() { machine_unlock(); } };
}

void sound_start(void) {
    for (int i = 0; i < 255; ++i) curve[i] = int(floor(255. * sin(i * 3.14159265358979323846 / 508.) + .5));
    all_voices_free();
    spu = new Spu(static_cast<u8*>(sound_memory(Spu::kRamBytes, 1)));
}
void sound_command(u32 command, const u8* d, u32 size) {
    Lock lock;
    if (!spu) return;
    if (command >= 0x190 && command <= 0x19f) return stream_command(command, d, size);
    if (command >= 0x2bc && command <= 0x2c5) return sample_command(command, d);
    switch (command) {
    case 0:
        if (size >= 24) {
            slip_ms = word(d, 20);
            block_count = word(d, 12) < 1024 ? word(d, 12) : 1024;
            memset(block_used, 0, sizeof block_used);
        }
        spu->setMasterVolume(FULL >> 1, FULL >> 1);
        break;
    case 1: terminate = true; break;
    case 2: spu->setMasterVolume(u16(half(d, 0)) >> 1, u16(half(d, 0)) >> 1); break;
    case 3: spu->reverb(word(d, 0)).setMode(word(d, 4)); // and the rest, as 4 does
    // fall through
    case 4:
        spu->reverb(word(d, 0)).setDepth(half(d, 8), half(d, 10));
        spu->reverb(word(d, 0)).setEcho(int(word(d, 12)), int(word(d, 16)));
        break;
    case 5: on_core1 = word(d, 0) != 0; break;
    case 0xc8: upload_at = word(d, 0); break;
    case 0xc9: spu->write(upload_at, d, size); uploaded = true; break;
    }
}
void sound_upload(u32 address, const u8* data, u32 size) {
    Lock lock;
    spu->silence(address, size);
    spu->write(address, data, size);
}
float sound_heard(u32 id) {
    Lock lock;
    const u64 now = machine_heard();
    const Place *a = nullptr, *b = nullptr; // on either side of now
    for (const Place& p : places) {
        if (p.stream != id || !p.frame) continue;
        if (p.frame <= now ? !a || p.frame > a->frame : false) a = &p;
        if (p.frame > now && (!b || p.frame < b->frame)) b = &p;
    }
    if (!a || !b || b->line <= a->line) return -1;
    return a->line + (b->line - a->line) * float(s32(now - a->frame)) / float(s32(b->frame - a->frame));
}
int sound_answer(u32* command, u8 data[16]) {
    Lock lock;
    if (!answer_count) return -1;
    const Answer a = answers[first_answer];
    first_answer = (first_answer + 1) % 512;
    --answer_count;
    *command = a.command;
    memcpy(data, a.words, 12);
    return a.size;
}
// A film's sound takes the place of the game's. Everything that plays stands still meanwhile, after fading for a moment.
static const s16* film_ring;
static const volatile u32* film_written;
static u32 film_room, film_at;
static u64 film_from; // the frame of all that is heard with which it begins
static float loud = 1; // the game's
void sound_film(const s16* ring, u32 room, const u32* written) {
    Lock lock;
    film_ring = ring; film_room = room; film_written = written;
    film_at = 0;
    film_from = rendered;
}
s64 sound_film_heard(void) { Lock lock; return s64(machine_heard()) - s64(film_from); }
static void film_render(s16* out, unsigned frames) { // at half, as the game's master volume has all
    for (; frames; --frames, ++film_at, ++rendered, out += 2) {
        const bool there = s32(*film_written - film_at) > 0; // what comes too late is not heard, or all after it would be late
        const s16* const from = film_ring + (film_at & (film_room - 1)) * 2;
        out[0] = there ? s16(from[0] >> 1) : 0;
        out[1] = there ? s16(from[1] >> 1) : 0;
    }
}
void sound_render(s16* out, unsigned frames) {
    static float mix[TICK * 2];
    while (frames) {
        Lock lock;
        if (film_ring && loud <= 0) { film_render(out, frames); return; }
        if (!to_tick) { tick(); to_tick = TICK; }
        const unsigned n = frames < to_tick ? frames : to_tick;
        memset(mix, 0, n * 8);
        spu->mix(mix, n);
        if (film_ring || loud < 1) for (unsigned i = 0; i < n; ++i) { // a hundredth of a second
            loud += film_ring ? -1.f / 480 : 1.f / 480;
            loud = loud < 0 ? 0 : loud > 1 ? 1 : loud;
            mix[i * 2] *= loud; mix[i * 2 + 1] *= loud;
        }
        for (unsigned i = 0; i < n * 2; ++i) out[i] = s16(mix[i] * 32768.f);
        out += n * 2;
        frames -= n;
        to_tick -= n;
        rendered += n;
    }
}
