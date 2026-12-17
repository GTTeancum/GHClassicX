#include "display.h"

#include <hal/video.h>
#include <pbkit/pbkit.h>

namespace ghx {
namespace {
void readLayout(VideoInfo& v) {
    const VIDEO_MODE mode = XVideoGetMode();
    v.bpp = mode.bpp;
    v.refresh = mode.refresh;
    v.pitch = pb_back_buffer_pitch();
    const KIRQL level = KeRaiseIrqlToDpcLevel();
    const unsigned char saved = VIDEOREG8(NV_PRMCIO_CRX__COLOR);
    auto read = [](uint8_t index) -> unsigned {
        VIDEOREG8(NV_PRMCIO_CRX__COLOR) = index;
        return VIDEOREG8(NV_PRMCIO_CRX__COLOR + 1);
    };
    const unsigned low = read(0x13), high = read(0x19), overflow = read(7);
    v.stride = (low + ((high & 0xe0) << 3)) * 8;
    v.pixel = read(0x28);
    v.columns = (read(1) + 1) * 8;
    v.rows = 1 + read(0x12) + ((overflow & 2) << 7) + ((overflow & 64) << 3);
    VIDEOREG8(NV_PRMCIO_CRX__COLOR) = saved;
    KfLowerIrql(level);
}

bool matches(const VideoInfo& v) {
    const auto& b = v.buffers;
    const auto mode = XVideoGetMode();
    return unsigned(mode.width) == v.width && unsigned(mode.height) == v.height &&
           v.bpp == 32 && v.refresh == REFRESH_60HZ && v.pitch == 4 * v.width &&
           v.columns == v.width && v.rows == v.height && v.stride == v.pitch && (v.pixel & 3) == 3 &&
           pb_back_buffer_width() == v.width && pb_back_buffer_height() == v.height &&
           b.colorFormat == NV097_SET_SURFACE_FORMAT_COLOR_LE_A8R8G8B8 &&
           b.depthFormat == NV097_SET_SURFACE_FORMAT_ZETA_Z24S8 &&
           b.colorBytes == v.pitch * v.height && b.depthPitch == v.pitch &&
           b.depthBytes == b.depthPitch * v.height && v.frequency;
}
}

bool Display::fail(VideoError error) {
    if (failure == VideoError::None) {
        failure = error;
        if (trace.error) trace.error(trace.context, error);
    }
    return false;
}

bool Display::open(Resolution resolution, Trace sink) {
    if (initialized) return false;
    trace = sink;
    failure = VideoError::None;
    if (!sink.interval || !sink.video || !sink.error) return fail(VideoError::Logging);
    video = {};
    const bool hd = resolution == Resolution::P720;
    video.width = hd ? 1280 : 640;
    video.height = hd ? 720 : 480;
    video.frequency = KeQueryPerformanceFrequency();
    video.encoder = XVideoGetEncoderSettings();
    // HAL may otherwise return 640x480 interlaced for the same tuple.
    if ((video.encoder & VIDEO_ADAPTER_MASK) != AV_PACK_HDTV ||
        (video.encoder & VIDEO_STANDARD_MASK) == 0x300 ||
        !(video.encoder & (hd ? VIDEO_MODE_720P : VIDEO_MODE_480P))) return fail(VideoError::Encoder);
    if (!XVideoSetMode(video.width, video.height, 32, REFRESH_60HZ)) return fail(VideoError::Mode);
    pb_set_color_format(NV097_SET_SURFACE_FORMAT_COLOR_LE_A8R8G8B8, false);
    pb_size(1024 * 1024);
    if (pb_init()) return fail(VideoError::Graphics);
    initialized = true;
    readLayout(video);
    ghx_begin_scanout(&video.buffers);
    if (!sink.video(sink.context, video)) return fail(VideoError::Logging);
    if (!matches(video)) return fail(VideoError::Layout);
    queued = serial = blank = distinctBlank = observedId = 0;
    front = {};
    front.address = video.buffers.front;
    tick = 0;
    active = recording = false;
    return true;
}

void Display::close() {
    if (!initialized) return;
    if (!recording && failure == VideoError::None) retire();
    ghx_end_scanout();
    pb_kill();
    initialized = false;
}

bool Display::observe(const GhxBlank& b) {
    if (tick && (b.blank != blank + 1 || b.tick <= tick)) return fail(VideoError::LostEvents);
    if (b.before != front.address || (b.selected ? b.after != b.selected : b.after != b.before))
        return fail(VideoError::Readback);
    // A programmed address is only credited once it survives until the
    // following interrupt, with the matching completion and frame token.
    if (front.id && tick) {
        const bool playing = front.phase == Phase::Playing;
        const bool repeat = playing && active && (front.id == observedId ||
            (front.epoch == distinctEpoch && front.sample <= distinctSample));
        const unsigned periods = playing && active ? blank - distinctBlank : 0;
        const unsigned skipped = playing && active && front.id > observedId ?
                                 front.id - observedId - 1 : 0;
        if (!trace.interval(trace.context, {front, tick, blank, periods, skipped, repeat}))
            return fail(VideoError::Logging);
        if (!repeat) {
            distinctBlank = blank;
            distinctEpoch = front.epoch;
            distinctSample = front.sample;
        }
        observedId = front.id;
        active = playing;
    }
    tick = b.tick;
    blank = b.blank;
    if (b.selected) {
        if (!queued || pending[0].id != b.frame || pending[0].address != b.after ||
            b.completed < pending[0].submitted || b.completed > b.tick)
            return fail(VideoError::Queue);
        front = pending[0];
        front.completed = b.completed;
        if (--queued) pending[0] = pending[1];
    }
    return true;
}

bool Display::poll() {
    GhxBlank event;
    for (;;) {
        const int status = ghx_next_blank(&event);
        if (!status) return true;
        if (status < 0) return fail(VideoError::LostEvents);
        if (!observe(event)) return false;
    }
}

bool Display::acquire() {
    if (!initialized || recording || failure != VideoError::None) return false;
    next = {};
    next.start = KeQueryPerformanceCounter();
    const unsigned target = MmGetPhysicalAddress(pb_back_buffer());
    for (;;) {
        if (!poll()) return false;
        if (queued < 2 && target != front.address) break;
        if (KeQueryPerformanceCounter() - next.start > video.frequency) return fail(VideoError::Timeout);
        SDL_Delay(1);
    }
    if (queued && pending[0].address == target) return fail(VideoError::Ownership);
    next.address = target;
    next.acquired = KeQueryPerformanceCounter();
    startWrap = ghx_wrap_count();
    recording = true;
    return true;
}

void Display::simulation(const Concert& concert) {
    if (!recording) return;
    const Song& song = concert.play().song();
    next.simulated = KeQueryPerformanceCounter();
    next.phase = concert.play().phase();
    next.audio = song.consumedFrames();
    next.epoch = song.epoch();
    next.sample = song.position();
    next.poll = song.inputPoll();
    next.emptyPolls = concert.emptyPolls();
    if (const auto* selection = concert.selection()) {
        next.mode = selection->config().mode;
        next.players = selection->config().count();
    }
}

void Display::menuSample(uint32_t at) {
    if (!recording) return;
    next.simulated = KeQueryPerformanceCounter();
    next.phase = Phase::Idle;
    next.sample = at;
}

bool Display::submit(const DrawStats& stats) {
    if (!recording || !next.simulated || failure != VideoError::None) return fail(VideoError::Frame);
    if (!poll()) return false;
    if (MmGetPhysicalAddress(pb_back_buffer()) != next.address || next.address == front.address)
        return fail(VideoError::Ownership);
    next.id = ++serial;
    next.draws = stats;
    next.wraps = ghx_wrap_count() - startWrap;
    next.submitted = KeQueryPerformanceCounter();
    if (!serial || queued >= 2 || ghx_queue(serial)) return fail(VideoError::Queue);
    pending[queued++] = next;
    recording = false;
    return true;
}

bool Display::playFrame(Concert& concert, Stage& stage, const Program (&programs)[5], GameDraw game) {
    if (!concert.selection() || !game.prepare || !game.overlay) return fail(VideoError::Frame);
    if (!acquire()) return false;
    // Poll input after any ownership wait. Session advances both seats and
    // the shared pose from one consumed cursor before camera selection.
    concert.play().update();
    simulation(concert);
    SceneFrame scene{};
    DrawStats stats{}, overlay{};
    if (!game.prepare(game.context, concert, video, scene) ||
        !stage.beginFrame(video.width, video.height, scene.clear) ||
        !stage.draw(scene.camera, scene.lights, programs, stats, scene.visibility) ||
        !game.overlay(game.context, concert, video, overlay)) return fail(VideoError::Frame);
    stats.draws += overlay.draws;
    stats.triangles += overlay.triangles;
    stats.hidden += overlay.hidden;
    stats.culled += overlay.culled;
    return submit(stats);
}

bool Display::retire() {
    if (!initialized || recording || failure != VideoError::None) return false;
    const uint64_t start = KeQueryPerformanceCounter();
    for (;;) {
        if (!poll()) return false;
        // The selected buffer is confirmed on the next blank. A previous
        // frame's confirmation cannot retire the last frame of a scene.
        if (!queued && observedId == front.id && !pb_busy()) return true;
        if (KeQueryPerformanceCounter() - start > video.frequency) return fail(VideoError::Timeout);
        SDL_Delay(1);
    }
}

bool Display::transition(bool (*load)(void*), void* context) {
    if (!load || !retire() || front.phase == Phase::Playing) return false;
    // A long HDD load can span more than the ISR ring's 256 blanks. Give
    // this thread exclusive ownership of poll and the trace producer until
    // the load returns. Never stop scanout accounting across transitions.
    struct Pump { Display* display; SDL_sem* stop; SDL_atomic_t done; } pump{this, SDL_CreateSemaphore(0), {}};
    if (!pump.stop) return fail(VideoError::Logging);
    SDL_Thread* worker = SDL_CreateThread([](void* data) -> int {
        auto& p = *static_cast<Pump*>(data);
        while (!SDL_AtomicGet(&p.done)) {
            if (!p.display->poll()) return 1;
            const int status = SDL_SemWaitTimeout(p.stop, 4);
            if (!status) return 0;
            if (status != SDL_MUTEX_TIMEDOUT) return 1;
        }
        return 0;
    }, "GHX load scanout", &pump);
    if (!worker) {
        SDL_DestroySemaphore(pump.stop);
        return fail(VideoError::Logging);
    }
    const bool loaded = load(context);
    SDL_AtomicSet(&pump.done, 1);
    SDL_SemPost(pump.stop);
    int result = 1;
    SDL_WaitThread(worker, &result);
    SDL_DestroySemaphore(pump.stop);
    if (result) return fail(VideoError::Logging);
    return poll() && loaded;
}
} // namespace ghx
