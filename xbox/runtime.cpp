#include "runtime.h"

namespace ghx {
bool Runtime::finish(Screen target, bool ok) {
    // Only the application produces log entries after the scanout pump joins.
    if (!log.previewError(concert.takePreviewError())) ok = false;
    if (ok) ok = memory.measure(usage) && log.memory(usage);
    if (!ok) log.runtimeError(unsigned(target), unsigned(loaded), unsigned(song), unsigned(saved));
    state = ok ? target : Screen::Error;
    return ok;
}

bool Runtime::open(Resolution mode, const char* build, const char* scenario) {
    if (attempted) return false;
    attempted = true;
    state = Screen::Error;
    if (!log.open(build, scenario) || !display.open(mode, log.sink())) return false;
    return finish(Screen::Library, display.transition([](void* context) {
        auto& r = *static_cast<Runtime*>(context);
        if (!r.memory.allocate() || !r.concert.initialize() || !r.pads.open()) return false;
        r.saved = r.memory.library(r.catalog, r.saves, r.list);
        if (r.saved != SaveStatus::Ok && r.saved != SaveStatus::New &&
            r.saved != SaveStatus::Recovered) return false;
        if (!r.memory.keep(r.flow.load(r.memory.chart(), r.memory.chartBytes(), r.catalog))) return false;
        r.usage.gameplay = r.memory.limits().gameplay - r.memory.chartBytes();
        r.initialized = true;
        return true;
    }, this));
}

bool Runtime::close() {
    if (state == Screen::Closed) return true;
    bool ok = state != Screen::Error;
    if (initialized) {
        const auto status = concert.unload();
        if (!log.previewError(concert.takePreviewError())) ok = false;
        if (status != SaveStatus::Ok) {
            saved = status;
            ok = false;
        }
    }
    if (!ok) log.runtimeError(unsigned(state), unsigned(loaded), unsigned(song), unsigned(saved));
    pads.close();
    display.close();
    state = Screen::Closed;
    return log.close() && ok;
}

bool Runtime::change(unsigned id, const Setup* setup, const Pick* pick, bool menu) {
    struct Request { Runtime& self; unsigned scene; const Setup* setup; const Pick* pick; bool menu; };
    Request change{*this, id, setup, pick, menu};
    const bool ok = display.transition([](void* context) {
        auto& request = *static_cast<Request*>(context);
        auto& r = request.self;
        r.saved = r.concert.unload();
        if (r.saved != SaveStatus::Ok) return false;
        const auto* config = request.setup;
        r.loaded = r.scene.load(r.catalog, r.memory, r.display.info(), request.scene,
                                config ? config->count() : 0, r.usage);
        if (r.loaded != SceneError::None) return false;
        if (!config) {
            if (request.menu != r.scene.menu) return false;
            r.pads.poll();
            r.pads.enterMenu();
            if (request.menu) return true;
            if (r.list.incoming() != r.list.current() && !r.list.take()) return false;
            return r.paper.open(r.scene.layout);
        }
        r.song = r.catalog.start(r.concert, *request.pick, *config, r.memory.chart(),
                                 r.memory.chartBytes(), r.memory.streams(), Stems::capacity);
        if (r.song == LoadError::Save) r.saved = r.concert.saveError();
        if (r.song != LoadError::None) return false;
        r.usage.gameplay += r.concert.selection()->used();
        return true;
    }, &change);
    return finish(setup ? Screen::Concert : menu ? Screen::Menu : Screen::Setlist, ok);
}

bool Runtime::menu(unsigned id) {
    if (!initialized || state == Screen::Closed || phase() == Phase::Playing) return false;
    if ((state != Screen::Menu || usage.scene != id) && !change(id, nullptr, nullptr, true))
        return false;
    return scene.compose(values, list, saves);
}

bool Runtime::drawMenu(uint32_t sample) {
    if (state != Screen::Menu || !display.acquire()) return false;
    pads.poll();
    const auto& video = display.info();
    const auto& frame = scene.highway.venue();
    if (!scene.stage.sample(sample)) return display.frameError();
    display.menuSample(sample);
    DrawStats stats{};
    if (!scene.stage.beginFrame(video.width, video.height, frame.clear) ||
        !scene.stage.draw(frame.camera, frame.lights, programs, stats, frame.visibility))
        return display.frameError();
    if (scene.text.size()) {
        DrawStats labels{};
        if (!scene.stage.draw(frame.camera, frame.lights, programs, labels, nullptr,
                              nullptr, 0, scene.text.data(), scene.text.size())) return display.frameError();
        stats.triangles += labels.triangles;
        stats.draws += labels.draws;
    }
    return display.submit(stats);
}

bool Runtime::show(unsigned campaign, unsigned slot, Mode mode, Engine engine,
                   Difficulty difficulty, bool allAccess) {
    if (!initialized || state == Screen::Closed || phase() == Phase::Playing ||
        !list.open(campaign, slot, mode, engine, difficulty, allAccess)) return false;
    selectedMode = mode;
    return change(catalog.campaigns()[list.current()].game, nullptr, nullptr);
}

bool Runtime::turn(unsigned game) {
    if (state != Screen::Setlist || !list.queue(game)) return false;
    return change(catalog.campaigns()[game].game, nullptr, nullptr);
}

bool Runtime::browse(unsigned port, PaperEvent& event) {
    if (state != Screen::Setlist || port >= 4) return false;
    if (paper.frame(display, pads, port, scene.stage, programs, scene.highway.venue(), event))
        return true;
    state = Screen::Error;
    return false;
}

bool Runtime::start(unsigned venueScene, Setup setup) {
    Pick pick;
    if ((state != Screen::Setlist && state != Screen::Menu) ||
        setup.mode != selectedMode || !list.selection(pick)) return false;
    return change(venueScene, &setup, &pick);
}

bool Runtime::purchase(Pick pick, Engine engine) {
    if (state != Screen::Menu || !catalog.buy(saves, pick, engine)) return false;
    return finish(Screen::Menu, display.transition([](void* context) {
        auto& r = *static_cast<Runtime*>(context);
        r.saved = r.saves.commit();
        return r.saved == SaveStatus::Ok;
    }, this));
}

bool Runtime::execute() {
    if (state != Screen::Library) return false;
    if (flow.run(*this)) return true;
    state = Screen::Error;
    return false;
}

bool Runtime::play(const track::Overlay* layer) {
    if (state != Screen::Concert) return false;
    scene.highway.overlay(layer);
    if (display.playFrame(concert, scene.stage, programs, scene.highway.gameDraw())) return true;
    state = Screen::Error;
    return false;
}

bool Runtime::saveResults() {
    if (state != Screen::Concert || phase() != Phase::Results) return false;
    return display.transition([](void* context) {
        auto& r = *static_cast<Runtime*>(context);
        r.saved = r.concert.saveResults();
        return r.saved == SaveStatus::Ok;
    }, this);
}
} // namespace ghx
