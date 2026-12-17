#pragma once

#include "display.h"

namespace ghx {
namespace track {
struct CameraBox {
    uint32_t node;
    float nearPlane, farPlane, fov, zStart, zEnd, left, top, right, bottom;
    bool resolve(unsigned nodes, const VideoInfo& video, Lens& result) const;
};
struct Counter { float x, y, z, step; };
struct Overlay { Group group; CameraBox camera; };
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
