#pragma once

#include "highway.h"

namespace ghx {
class Runtime;

// Tables reference one another by index. Only a successful installer
// resolution may produce a screen, song route or venue overlay.
class Flow {
public:
    unsigned load(void* storage, unsigned capacity, const Catalog& library);
    bool run(Runtime& runtime);
private:
    enum class Kind : uint32_t { Menu, List, Play, Overlay, Quit, Shop };
    enum class Event : uint32_t {
        Press, Timeout, Accept, Back, Phase, Locked, Disconnected,
        Empty, Available, Owned, Insufficient
    };
    enum class Action : uint32_t {
        None, Campaign, Band, Profile, Turn, Resume, Restart, Buy, Jump,
        Clear, Append, Backspace, NameBand, NameProfile, PreviousOffer, NextOffer, Purchase
    };
    struct Header {
        char tag[4];
        uint32_t bytes, crc, catalog, boot, game, nodes, edges, setups, routes, layers;
    };
    struct Node {
        Kind kind;
        uint32_t preset, scene, first, count, begin, end, loop, owner;
    };
    struct Edge {
        Event event;
        uint32_t value, port;
        Action action;
        uint32_t argument, target;
    };
    struct Player {
        uint32_t part, difficulty, engine, flags;
        int32_t sync;
        uint32_t port;
        uint16_t frets[5], star, strum, speed, length, head, tail, release;
        float gain, activation, measures;
        CrowdDeltas crowd;
    };
    struct Preset {
        uint32_t mode, flags;
        uint16_t numerator, denominator, easy, hard;
        float minimum, maximum, initial, lose;
        Player players[2];
    };
    struct Route { uint32_t low, high, preset, scene, fallback, tier; };
    struct Layer { uint32_t id, scene; track::Overlay overlay; };
    const Header* h = nullptr;
    const Node* nodes = nullptr;
    const Edge* edges = nullptr;
    const Preset* presets = nullptr;
    const Route* routes = nullptr;
    const Layer* layers = nullptr;
    unsigned game = 0, band = 0, venue = 0;
    unsigned offerIndex = 0;
    Engine shopEngine = Engine::GH2;
    bool configure(unsigned index, Setup& setup) const;
    unsigned destination(Runtime& r, unsigned preset, Setup& setup) const;
    bool enter(Runtime& r, const Node& node);
    bool apply(Runtime& r, const Edge& edge);
    const track::Overlay* overlay(unsigned id) const;
};
} // namespace ghx
