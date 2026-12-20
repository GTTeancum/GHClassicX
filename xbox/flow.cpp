#include "flow.h"
#include "checksum.h"
#include "runtime.h"

#include <stdio.h>
#include <string.h>

namespace ghx {
unsigned Flow::load(void* storage, unsigned capacity, const Catalog& library) {
    static_assert(sizeof(Header) == 44 && sizeof(Node) == 36 && sizeof(Edge) == 24);
    static_assert(sizeof(Preset) == 184 && sizeof(Route) == 24 && sizeof(Layer) == 56);
    if (!storage || (uintptr_t(storage) & 3) || capacity < sizeof(Header)) return 0;
    FILE* f = fopen("D:\\00000000.GXU", "rb");
    if (!f) return 0;
    auto& header = *static_cast<Header*>(storage);
    const bool ok = fread(storage, 1, sizeof(Header), f) == sizeof(Header) &&
        !memcmp(header.tag, "GXU2", 4) && header.bytes >= sizeof(Header) && header.bytes <= capacity &&
        fread(&header + 1, 1, header.bytes - sizeof(Header), f) == header.bytes - sizeof(Header) &&
        fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok || header.catalog != library.checksumValue() || header.boot >= header.nodes ||
        header.game >= library.count() || !header.setups || !header.routes ||
        sizeof(Header) + uint64_t(header.nodes)*sizeof(Node) + uint64_t(header.edges)*sizeof(Edge) +
        uint64_t(header.setups)*sizeof(Preset) + uint64_t(header.routes)*sizeof(Route) +
        uint64_t(header.layers)*sizeof(Layer) != header.bytes) return 0;
    const auto expected = header.crc;
    header.crc = 0;
    const bool intact = checksum(storage, header.bytes) == expected;
    header.crc = expected;
    if (!intact) return 0;
    h = &header;
    nodes = reinterpret_cast<const Node*>(h + 1);
    edges = reinterpret_cast<const Edge*>(nodes + h->nodes);
    presets = reinterpret_cast<const Preset*>(edges + h->edges);
    routes = reinterpret_cast<const Route*>(presets + h->setups);
    layers = reinterpret_cast<const Layer*>(routes + h->routes);
    for (unsigned i = 0; i < h->nodes; ++i) {
        const auto& n = nodes[i];
        if (n.kind > Kind::Shop || n.owner >= 4 || n.first > h->edges ||
            n.count > h->edges - n.first || (!n.count && n.kind != Kind::Quit) ||
            ((n.kind == Kind::List || n.kind == Kind::Play) && n.preset >= h->setups) ||
            (n.kind == Kind::Shop && n.preset > unsigned(Engine::GH2)) ||
            ((n.kind == Kind::Menu || n.kind == Kind::Shop) &&
             (!n.scene || n.end <= n.begin || n.loop < n.begin || n.loop > n.end)))
            return 0;
        for (unsigned j = 0; j < n.count; ++j) {
            const auto& e = edges[n.first + j];
            if (e.action == Action::Buy && (n.kind != Kind::Menu || e.event != Event::Press ||
                                           e.port != n.owner || (e.argument >> 16) > 1)) return 0;
            if ((e.event >= Event::Empty || e.action >= Action::PreviousOffer) &&
                (n.kind != Kind::Shop || e.port != n.owner || !e.value || e.value > UINT16_MAX))
                return 0;
            if (e.action == Action::Purchase && e.event != Event::Available) return 0;
            if ((e.action == Action::PreviousOffer || e.action == Action::NextOffer) &&
                e.event != Event::Press) return 0;
        }
    }
    for (unsigned i = 0; i < h->edges; ++i) {
        const auto& e = edges[i];
        if (e.event > Event::Insufficient || e.action > Action::Purchase || e.target >= h->nodes ||
            e.port >= 4 || (e.event == Event::Press && (!e.value || e.value > UINT16_MAX)) ||
            ((e.action == Action::Campaign || e.action == Action::Turn) && e.argument >= library.count()))
            return 0;
    }
    for (unsigned i = 0; i < h->setups; ++i) {
        Setup setup{};
        if (!configure(i, setup)) return 0;
    }
    for (unsigned i = 0; i < h->routes; ++i) {
        const auto& route = routes[i];
        if (!route.scene || route.preset >= h->setups || bool(route.tier) != bool(route.fallback) ||
            (route.tier && ((!route.low && !route.high) ||
                            presets[route.preset].mode != unsigned(Mode::Quickplay)))) return 0;
    }
    return h->bytes;
}

bool Flow::configure(unsigned index, Setup& setup) const {
    const auto& p = presets[index];
    if (p.mode > unsigned(Mode::Coop) || p.flags > 3 || !p.numerator || !p.denominator ||
        !p.easy || !p.hard) return false;
    setup.mode = Mode(p.mode);
    setup.rate = {p.numerator, p.denominator};
    setup.noFail = p.flags & 1;
    setup.easySpeed = p.easy;
    setup.hardSpeed = p.hard;
    setup.crowd = {p.minimum, p.maximum, p.initial, p.lose, {}};
    for (unsigned i = 0; i < setup.count(); ++i) {
        const auto& s = p.players[i];
        auto& out = setup.player[i];
        if (s.part > 3 || s.difficulty > 3 || s.engine > 1 || s.flags > 255 || s.port >= 4 ||
            ((s.flags & 128) && setup.mode != Mode::Coop) ||
            (i && s.port == p.players[0].port)) return false;
        out.part = Part(s.part);
        out.difficulty = Difficulty(s.difficulty);
        out.rules = {Engine(s.engine), 170, bool(s.flags & 1), bool(s.flags & 2)};
        out.layout.joypad = s.flags & 4;
        out.leftHanded = s.flags & 8;
        out.alternatePart = s.flags & 128;
        out.syncSamples = s.sync;
        out.port = uint8_t(s.port);
        out.speedTenths = s.speed;
        out.highwayLength = s.length;
        out.layout.star = s.star;
        out.layout.strum = s.strum;
        memcpy(out.layout.frets, s.frets, sizeof(s.frets));
        out.scoring = {s.head, s.tail, s.gain, s.activation, s.measures, s.release,
                       bool(s.flags & 16), bool(s.flags & 32), bool(s.flags & 64)};
        if (!out.scoring.valid()) return false;
        setup.crowd.player[i] = s.crowd;
    }
    return !setup.hasMeter() || setup.crowd.valid(setup.count());
}

const track::Overlay* Flow::overlay(unsigned id) const {
    for (unsigned i = 0; i < h->layers; ++i)
        if (layers[i].scene == venue && layers[i].id == id) return &layers[i].overlay;
    return nullptr;
}

unsigned Flow::destination(Runtime& r, unsigned preset, Setup& setup) const {
    Pick pick{};
    SongInfo info{};
    if (!configure(preset, setup) || setup.mode != r.selectedMode ||
        !r.songs().selection(pick) || !r.library().resolveParts(pick, setup) ||
        !r.songs().read(r.songs().cursor(), info)) return 0;
    unsigned fallback = 0;
    for (unsigned i = 0; i < h->routes; ++i) {
        const auto& route = routes[i];
        if (route.preset != preset) continue;
        const uint64_t song = (uint64_t(route.high) << 32) | route.low;
        if (!song) fallback = route.scene;
        else if (song == info.id) {
            if (route.tier) {
                const auto& campaign = r.library().campaigns()[pick.game];
                if (route.tier > campaign.venueCount) return 0;
                // Use tier visibility across saved bands, independent of an
                // individual encore lock or the current player's difficulty.
                const auto first = campaign.venues[route.tier - 1].first;
                if (r.storage().access(pick.game, first, pick.allAccess) == Access::Hidden)
                    return route.fallback;
            }
            return route.scene;
        }
    }
    return fallback;
}

bool Flow::enter(Runtime& r, const Node& node) {
    Setup setup{};
    if (node.kind != Kind::Shop) r.values.offer = {};
    switch (node.kind) {
    case Kind::Menu: return r.menu(node.scene);
    case Kind::Shop:
        shopEngine = Engine(node.preset);
        return r.library().offer(r.storage(), game, band, shopEngine, offerIndex, r.values.offer) &&
               r.menu(node.scene);
    case Kind::List:
        return configure(node.preset, setup) && r.show(game, band, setup.mode,
            setup.player[0].rules.engine, setup.player[0].difficulty, presets[node.preset].flags & 2);
    case Kind::Play: {
        if (r.screen() == Screen::Concert) return r.phase() == Phase::Playing;
        venue = destination(r, node.preset, setup);
        r.values.players = 0;
        return venue && r.start(venue, setup);
    }
    case Kind::Overlay:
        return r.screen() == Screen::Concert && r.phase() != Phase::Playing && overlay(node.scene);
    case Kind::Quit: return true;
    }
    return false;
}

bool Flow::apply(Runtime& r, const Edge& edge) {
    const unsigned arg = edge.argument;
    auto& input = r.values.input;
    switch (edge.action) {
    case Action::None: return true;
    case Action::Campaign: game = arg; offerIndex = 0; return true;
    case Action::Band:
        if (!r.storage().bandName(arg)) return false;
        band = arg;
        offerIndex = 0;
        return true;
    case Action::Profile: return r.storage().signIn(edge.port, arg);
    case Action::Turn: return r.turn(arg);
    case Action::Resume: return r.session().resume();
    case Action::Restart: return r.session().restart();
    case Action::Buy:
        if ((arg >> 16) > 1) return false;
        return r.purchase({game, arg & 65535, band, false}, Engine(arg >> 16));
    case Action::PreviousOffer: case Action::NextOffer: {
        const unsigned count = r.values.offer.count;
        if (!count) return false;
        const unsigned step = edge.action == Action::NextOffer ? 1 : count - 1;
        offerIndex = (offerIndex + step) % count;
        return true;
    }
    case Action::Purchase:
        return r.values.offer.state == OfferState::Available &&
               r.purchase(r.values.offer.pick, shopEngine);
    case Action::Jump: return r.sheet().jump(arg);
    case Action::Clear: memset(input, 0, sizeof(input)); return true;
    case Action::Append: {
        // A keyboard link carries one Unicode scalar. Keep names terminated
        // without truncating a multibyte character at the save boundary.
        if (arg < 32 || arg > 0x10ffff || (arg >= 0xd800 && arg <= 0xdfff)) return false;
        const unsigned n = arg < 128 ? 1 : arg < 2048 ? 2 : arg < 65536 ? 3 : 4;
        const unsigned at = strlen(input);
        if (at + n >= sizeof(input)) return false;
        unsigned code = arg;
        for (unsigned i = n - 1; i; --i) {
            input[at+i] = char(128 | (code & 63));
            code >>= 6;
        }
        const unsigned lead[] = {0, 0, 192, 224, 240};
        input[at] = char(lead[n] | code);
        input[at+n] = 0;
        return true;
    }
    case Action::Backspace: {
        unsigned at = strlen(input);
        if (at) {
            do { --at; } while (at && (uint8_t(input[at]) & 192) == 128);
            memset(input + at, 0, sizeof(input) - at);
        }
        return true;
    }
    case Action::NameBand:
        if (!r.storage().nameBand(arg, input)) return false;
        band = arg;
        return true;
    case Action::NameProfile: {
        Profile profile{};
        if (const auto* old = r.storage().profile(arg)) profile = *old;
        memcpy(profile.name, input, sizeof(input));
        return r.storage().edit(arg, profile) && r.storage().signIn(edge.port, arg);
    }
    }
    return false;
}

bool Flow::run(Runtime& r) {
    if (!h) return false;
    game = h->game;
    unsigned current = h->boot;
    for (;;) {
        const auto& node = nodes[current];
        if (node.kind == Kind::Quit) return true;
        if (!enter(r, node)) return false;
        const auto start = SDL_GetTicks();
        uint64_t focus = 0;
        unsigned rest = 0;
        for (;;) {
            const uint64_t elapsed = uint64_t(uint32_t(SDL_GetTicks() - start)) * 48;
            PaperEvent paper = PaperEvent::None;
            if (node.kind == Kind::Menu || node.kind == Kind::Shop) {
                uint64_t at = node.begin + elapsed;
                if (at >= node.end)
                    at = node.loop == node.end ? node.end - 1 :
                         node.loop + (at - node.end) % (node.end - node.loop);
                if (!r.drawMenu(uint32_t(at))) return false;
            } else if (node.kind == Kind::List) {
                if (!r.browse(node.owner, paper)) return false;
                // Resolve against the actual play preset before leaving the
                // paper, including both selected difficulties and song route.
                if (paper == PaperEvent::Accept) {
                    for (unsigned i = 0; i < node.count; ++i) {
                        const auto& e = edges[node.first+i];
                        if (e.event != Event::Accept) continue;
                        const auto& target = nodes[e.target];
                        Setup candidate{};
                        if (target.kind == Kind::Play && !destination(r, target.preset, candidate))
                            paper = PaperEvent::Locked;
                        break;
                    }
                }
            } else {
                const auto before = r.phase();
                if (!r.play(node.kind == Kind::Overlay ? overlay(node.scene) : nullptr)) return false;
                if (r.phase() >= Phase::AudioError) return false;
                if (before != Phase::Results && r.phase() == Phase::Results) {
                    r.values.players = 0;
                    for (unsigned i = 0; i < 2; ++i) {
                        const auto* result = r.session().result(i);
                        if (!result) break;
                        r.values.results[r.values.players++] = *result;
                    }
                    if (!r.saveResults()) return false;
                }
            }
            if (node.kind == Kind::List || node.kind == Kind::Shop || node.kind == Kind::Menu) {
                Preview clip{};
                PlaybackRate rate{1, 1};
                if (node.kind == Kind::List) {
                    SongInfo selected{};
                    if (!r.songs().read(r.songs().cursor(), selected)) return false;
                    if (selected.access == Access::Playable) clip = selected.preview;
                    const auto& preset = presets[node.preset];
                    rate = {preset.numerator, preset.denominator};
                } else if (node.kind == Kind::Shop) {
                    clip = r.values.offer.song.preview;
                }
                // Match quickplay's nine stable polls before opening a preview.
                if (clip.song != focus) {
                    focus = clip.song;
                    rest = 0;
                }
                if (rest < 9) ++rest;
                if (rest < 9) clip = {};
                if (!r.concert.preview(clip, rate, r.memory.streams())) {
                    r.song = LoadError::Audio;
                    return false;
                }
                if (!r.log.previewError(r.concert.takePreviewError())) return false;
            }
            bool moved = false;
            for (unsigned i = 0; i < node.count; ++i) {
                const auto& e = edges[node.first+i];
                const auto& pad = r.port(e.port);
                bool fire = false;
                switch (e.event) {
                case Event::Press: fire = pad.connected && (pad.menu.pressed & e.value); break;
                case Event::Timeout: fire = elapsed >= e.value; break;
                case Event::Accept: fire = paper == PaperEvent::Accept; break;
                case Event::Back: fire = paper == PaperEvent::Back; break;
                case Event::Phase: fire = unsigned(r.phase()) == e.value; break;
                case Event::Locked: fire = paper == PaperEvent::Locked; break;
                case Event::Disconnected: fire = !pad.connected; break;
                case Event::Empty: case Event::Available: case Event::Owned: case Event::Insufficient:
                    fire = pad.connected && (pad.menu.pressed & e.value) &&
                           unsigned(e.event) - unsigned(Event::Empty) == unsigned(r.values.offer.state);
                    break;
                }
                if (!fire) continue;
                if (node.kind == Kind::Menu && nodes[e.target].kind == Kind::Play) {
                    Setup candidate{};
                    if (!destination(r, nodes[e.target].preset, candidate)) break;
                }
                if (!apply(r, e)) {
                    if (r.screen() == Screen::Error || r.phase() >= Phase::AudioError) return false;
                    break;
                }
                if (e.action == Action::Turn || e.action == Action::Jump) break;
                current = e.target;
                moved = true;
                break;
            }
            if (moved) break;
        }
    }
}
} // namespace ghx
