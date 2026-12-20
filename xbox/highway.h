#pragma once

#include "display.h"
#include "venue_tasks.h"

namespace ghx {
namespace track {
struct CameraBox {
    uint32_t node;
    float nearPlane, farPlane, fov, zStart, zEnd, left, top, right, bottom;
    bool resolve(unsigned nodes, const VideoInfo& video, Lens& result) const;
};
struct Counter { float x, y, z, step; };
struct Overlay { Group group; CameraBox camera; };
class VenueCues {
public:
    unsigned load(Extent file, void* storage, unsigned capacity, unsigned nodes, const VideoInfo& video);
    bool attach(Stage& stage, const Lighting& initial, unsigned players);
    bool prepare(uint32_t sample, const VideoInfo& video, SceneFrame& frame) const;
private:
    struct GroupState { uint32_t first, count, next; };
    struct Step {
        uint32_t flags, fade, first, count;
        CameraBox camera;
        Lighting lights;
        uint32_t action, actions;
    };
    struct Override { uint32_t node; int32_t value; };
    struct Action { uint32_t slot; motion::Switch command; };
    const Action* actions = nullptr;
    motion::Driver* drivers = nullptr;
    unsigned driverCount = 0;
    GroupState* groups = nullptr;
    const Step* steps = nullptr;
    const Override* overrides = nullptr;
    int8_t* visibility = nullptr;
    unsigned groupCount = 0, nodeCount = 0, cursor = 0;
    unsigned liveGroups = 0;
    unsigned channels = 0;
    const LightRules* rules = nullptr;
    LightState lighting{};
    bool live(unsigned channel, double frame, uint32_t sample);
    static void crowd(void* context, uint32_t sample, float value);
    static bool won(void* context, uint32_t sample);
    HitQueue pending{};
    const motion::VenueTempo* clock = nullptr;
    bool drain(uint32_t sample);
    uint32_t since = 0;
    bool valid = false;
    const CameraBox* shot = nullptr;
    Lighting base{}, start{};
    const Step* target = nullptr;
    void reset();
    bool dispatch(const Chart& chart, const Event& event);
    static void hit(void* context, StageHit hit);
    bool trigger(unsigned id, float frame, uint32_t sample);
    bool apply(GroupState& group, float frame, uint32_t sample);
    Lighting lightAt(uint32_t sample) const;
};
struct Layout {
    CameraBox board, hud;
    float fret[5], horizon, behind, tailUnit;
    uint32_t burstSamples;
    Counter numbers[3];
    Group surface[2], line[2], head[8][5], tail[4][5], button[2][5], flame[2][5];
    Group panel[2], digit[3][10], energy, crowd;
};
}

// Reuse the stage's resident authored mesh groups. One scratch list serves
// both seats because each submission copies its constants into the FIFO.
class Highway {
public:
    Highway(Stage& scene, const Program (&shaders)[5]) : stage(scene), programs(shaders) {}
    bool load(Extent file, Placement* scratch, unsigned capacity);
    unsigned players() const { return seats; }
    // Camera/light cues can change the venue view during Session::update.
    SceneFrame& venue() { return scene; }
    track::VenueCues cues;
    void overlay(const track::Overlay* layer) { panel = layer; }
    GameDraw gameDraw();
private:
    Stage& stage;
    const Program (&programs)[5];
    SceneFrame scene{};
    const track::Overlay* panel = nullptr;
    track::Layout layouts[2]{};
    Placement* items = nullptr;
    unsigned seats = 0, limit = 0, used = 0;
    bool put(Group group, float x = 0, float y = 0, float z = 0,
             float sx = 1, float sy = 1, float sz = 1);
    bool notes(const Concert& concert, uint8_t seat);
    bool hud(const Concert& concert, uint8_t seat);
    bool render(const Concert& concert, const VideoInfo& video, DrawStats& stats);
};
} // namespace ghx
