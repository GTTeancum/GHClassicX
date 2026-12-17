#include "controllers.h"

#include <SDL.h>

namespace ghx {
namespace {
constexpr SDL_GameControllerButton buttons[] = {
    SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X,
    SDL_CONTROLLER_BUTTON_Y, SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
    SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_BACK,
    SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_LEFTSTICK,
    SDL_CONTROLLER_BUTTON_RIGHTSTICK, SDL_CONTROLLER_BUTTON_DPAD_UP,
    SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT,
    SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
};

Buttons edges(uint16_t previous, uint16_t current) {
    return {current, uint16_t(current & ~previous), uint16_t(previous & ~current)};
}

uint8_t frets(const Layout& layout, uint16_t held) {
    uint8_t mask = 0;
    for (unsigned i = 0; i < 5; ++i)
        if (held & layout.frets[i]) mask |= 1u << i;
    return mask;
}
}

Controllers::~Controllers() { close(); }

bool Controllers::open() {
    if (!initialized)
        initialized = SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0;
    return initialized;
}

void Controllers::close() {
    if (!initialized) return;
    for (unsigned i = 0; i < 4; ++i) {
        if (devices[i]) SDL_GameControllerClose(devices[i]);
        devices[i] = nullptr;
        pads[i] = {};
        nav[i] = {};
    }
    for (auto& seat : seats) seat = {};
    SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    initialized = false;
}

void Controllers::discover() {
    const int count = SDL_NumJoysticks();
    for (int i = 0; i < count; ++i) {
        const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        if (id < 0 || SDL_GameControllerFromInstanceID(id) || !SDL_IsGameController(i))
            continue;
        auto* device = SDL_GameControllerOpen(i);
        if (!device) continue;
        const int port = SDL_GameControllerGetPlayerIndex(device);
        const int slot = port >= 1 && port <= 4 ? port - 1 : i;
        if (slot < 4 && !devices[slot]) devices[slot] = device;
        else SDL_GameControllerClose(device);
    }
}

void Controllers::read(unsigned index, uint32_t now, bool fresh) {
    auto* device = devices[index];
    Pad& pad = pads[index];
    Navigation& move = nav[index];
    uint16_t held = 0;
    for (unsigned i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i)
        if (SDL_GameControllerGetButton(device, buttons[i])) held |= 1u << i;
    if (SDL_GameControllerGetAxis(device, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16383)
        held |= LeftTrigger;
    if (SDL_GameControllerGetAxis(device, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16383)
        held |= RightTrigger;
    const int y = SDL_GameControllerGetAxis(device, SDL_CONTROLLER_AXIS_LEFTY);
    pad.connected = true;
    pad.buttons = edges(fresh ? held : pad.buttons.held, held);
    pad.whammy = y >= 0 ? 0 : uint8_t((-y * 255 + 16384) / 32768);

    // Preserve the reference menu latch (75% engage, 35% release).
    const bool up = -y > ((move.stick & Up) ? 11468 : 24576);
    const bool down = y > ((move.stick & Down) ? 11468 : 24575);
    move.stick = uint16_t((up ? Up : 0) | (down ? Down : 0));
    const uint16_t menu = held | move.stick;
    if (fresh) move.wait = menu;
    move.wait &= menu;
    pad.menu = edges(pad.menu.held, menu & ~move.wait);
    for (unsigned i = 0; i < 2; ++i) {
        const uint16_t bit = i ? Down : Up;
        if (pad.menu.pressed & bit) move.repeat[i] = now + 600;
        else if ((pad.menu.held & bit) && int32_t(now - move.repeat[i]) >= 0) {
            pad.menu.pressed |= bit;
            move.repeat[i] = now + 90;
        }
    }
}

void Controllers::poll() {
    if (!initialized) return;
    SDL_PumpEvents();
    SDL_GameControllerUpdate();
    SDL_FlushEvents(SDL_JOYAXISMOTION, SDL_CONTROLLERDEVICEREMAPPED);
    for (unsigned i = 0; i < 4; ++i) {
        if (devices[i] && !SDL_GameControllerGetAttached(devices[i])) {
            SDL_GameControllerClose(devices[i]);
            devices[i] = nullptr;
            nav[i] = {};
        }
        if (!devices[i]) {
            Pad& pad = pads[i];
            pad = {false, edges(pad.buttons.held, 0), edges(pad.menu.held, 0), 0};
        }
    }
    discover();
    const uint32_t now = SDL_GetTicks();
    for (unsigned i = 0; i < 4; ++i)
        if (devices[i]) read(i, now, !pads[i].connected);
}

bool Controllers::assign(unsigned seat, unsigned index, Layout layout) {
    if (seat >= 2 || index >= 4 || !pads[index].connected ||
        seats[1-seat].port == int(index)) return false;
    seats[seat] = {int(index), layout};
    return true;
}

void Controllers::unassign(unsigned seat) {
    if (seat < 2) seats[seat] = {};
}

void Controllers::enterMenu() {
    for (unsigned i = 0; i < 4; ++i) {
        nav[i].wait = pads[i].buttons.held | nav[i].stick;
        pads[i].menu = {};
    }
}

InputStatus Controllers::play(Song& song, uint64_t consumed) {
    Control batch[2]{};
    const uint8_t count = song.playerCount();
    bool pause = false;
    for (uint8_t i = 0; i < count; ++i) {
        const Binding& binding = seats[i];
        if (binding.port < 0 || !pads[binding.port].connected)
            return InputStatus::Disconnected;
        const Pad& pad = pads[binding.port];
        const Layout& layout = binding.layout;
        const Buttons& b = pad.buttons;
        const uint8_t held = frets(layout, b.held);
        const uint8_t prior = frets(layout, (b.held & ~b.pressed) | b.released);
        batch[i] = {consumed, song.epoch(), i, held, bool(b.pressed & layout.strum),
                    pad.whammy, bool(b.pressed & layout.star), layout.joypad,
                    uint8_t(held & ~prior)};
        pause |= bool(b.pressed & Start);
    }
    if (!song.update(consumed, batch, count)) return InputStatus::InvalidTime;
    if (song.isPaused()) return InputStatus::Paused;
    return pause ? InputStatus::StartPressed : InputStatus::Playing;
}
} // namespace ghx
