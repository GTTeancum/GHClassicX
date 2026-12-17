#pragma once

#include "song.h"

struct _SDL_GameController;

namespace ghx {

enum Button : uint16_t {
    A = 1, B = 2, X = 4, Y = 8, White = 16, Black = 32,
    Back = 64, Start = 128, LeftClick = 256, RightClick = 512,
    Up = 1024, Down = 2048, Left = 4096, Right = 8192,
    LeftTrigger = 16384, RightTrigger = 32768
};

struct Layout {
    uint16_t frets[5] = {LeftTrigger, White, Black, RightTrigger, A};
    uint16_t star = Back, strum = Up | Down;
    bool joypad = true;
};

struct Buttons {
    uint16_t held, pressed, released;
};

struct Pad {
    bool connected;
    Buttons buttons, menu;
    uint8_t whammy;
};

enum class InputStatus : uint8_t { Playing, Paused, StartPressed, Disconnected, InvalidTime };

// SDL's player index in NXDK corresponds to the one-based physical port.
// Public port numbers here are zero-based. Seats never move on disconnect.
class Controllers {
public:
    Controllers() = default;
    Controllers(const Controllers&) = delete;
    Controllers& operator=(const Controllers&) = delete;
    ~Controllers();
    bool open();
    void close();
    void poll();
    const Pad& port(unsigned index) const { return pads[index]; }
    bool assign(unsigned seat, unsigned port, Layout layout);
    void unassign(unsigned seat);
    // Call on menu entry so held frets cannot select an item or resume play.
    void enterMenu();
    // After poll(), read the audio device cursor and supply that same
    // timestamp to both seats. The session owns pausing the audio device.
    InputStatus play(Song& song, uint64_t consumed);

private:
    struct Binding {
        int port = -1;
        Layout layout{};
    };
    struct Navigation {
        uint16_t wait, stick;
        uint32_t repeat[2];
    };
    _SDL_GameController* devices[4]{};
    Pad pads[4]{};
    Navigation nav[4]{};
    Binding seats[2]{};
    bool initialized = false;
    void discover();
    void read(unsigned port, uint32_t now, bool fresh);
};
} // namespace ghx
