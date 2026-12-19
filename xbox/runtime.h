#pragma once

#include "scene.h"
#include "trace.h"
#include "flow.h"

namespace ghx {
enum class Screen { Closed, Library, Setlist, Concert, Error, Menu };

// Application-lifetime owner. Keep this off the Xbox thread stack because
// it includes the trace producer ring. The caller initializes SDL first.
class Runtime {
public:
    Runtime(const Program (&shaders)[5], StageEvents cues = {})
        : programs(shaders), list(catalog, saves, nullptr, 0), scene(shaders),
          paper(list, scene.text), concert(pads, scene.stage.events(cues), saves) {}
    ~Runtime() { close(); }
    bool open(Resolution mode, const char* build, const char* scenario);
    bool close();
    bool show(unsigned campaign, unsigned slot, Mode mode, Engine engine,
              Difficulty difficulty, bool allAccess);
    bool turn(unsigned game);
    bool menu(unsigned id);
    bool drawMenu(uint32_t sample);
    const Pad& port(unsigned index) const { return pads.port(index); }
    void latch() { pads.enterMenu(); }
    bool browse(unsigned port, PaperEvent& event);
    bool start(unsigned venueScene, Setup setup);
    bool play(const track::Overlay* layer = nullptr);
    bool execute();
    bool saveResults();
    bool purchase(Pick pick, Engine engine);
    Screen screen() const { return state; }
    Phase phase() const { return concert.play().phase(); }
    Session& session() { return concert.play(); }
    const Catalog& library() const { return catalog; }
    Saves& storage() { return saves; }
    Setlist& songs() { return list; }
    Paper& sheet() { return paper; }
    SceneFrame& venue() { return scene.highway.venue(); }
    VideoError videoError() const { return display.error(); }
    SaveStatus saveStatus() const { return saved; }
    SceneError sceneError() const { return loaded; }
    LoadError songError() const { return song; }
private:
    friend class Flow;
    MenuValues values{};
    // Reverse destruction order keeps the arenas alive after GPU shutdown
    // and the stream buffers alive until the last worker has exited.
    Residency memory;
    TraceLog log;
    Display display;
    Controllers pads;
    const Program (&programs)[5];
    Catalog catalog;
    Saves saves;
    Setlist list;
    Scene scene;
    Paper paper;
    Concert concert;
    Flow flow;
    MemoryUse usage{};
    Screen state = Screen::Closed;
    SaveStatus saved = SaveStatus::Invalid;
    SceneError loaded = SceneError::None;
    LoadError song = LoadError::None;
    Mode selectedMode = Mode::Quickplay;
    bool attempted = false, initialized = false;
    bool change(unsigned id, const Setup* setup, const Pick* pick, bool menu = false);
    bool finish(Screen target, bool ok);
};
} // namespace ghx
