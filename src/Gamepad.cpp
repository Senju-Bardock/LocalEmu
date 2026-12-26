#include "Gamepad.h"

#include <QDebug>

#include <algorithm>

#include "libretro.h"

Gamepad::Gamepad()
{
    // SDL has no window of its own here, Qt owns it
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // Qt already processes Windows messages; SDL must not do it too
    SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "0");

    m_ready = SDL_Init(SDL_INIT_GAMEPAD);
    if (!m_ready)
        qWarning() << "No gamepad support:" << SDL_GetError();
}

Gamepad::~Gamepad()
{
    for (SDL_Gamepad *pad : m_pads)
        SDL_CloseGamepad(pad);
    if (m_ready)
        SDL_Quit();
}

void Gamepad::poll()
{
    if (!m_ready)
        return;

    // SDL reports the pads already connected as "added" events too
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
            if (SDL_Gamepad *pad = SDL_OpenGamepad(event.gdevice.which)) {
                m_pads.push_back(pad);
                qInfo() << "Gamepad connected:" << SDL_GetGamepadName(pad);
            }
        } else if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
            SDL_Gamepad *pad = SDL_GetGamepadFromID(event.gdevice.which);
            const auto found = std::find(m_pads.begin(), m_pads.end(), pad);
            if (found != m_pads.end()) {
                SDL_CloseGamepad(pad);
                m_pads.erase(found);
                qInfo() << "Gamepad disconnected";
            }
        }
    }
}

bool Gamepad::isPressed(unsigned id) const
{
    // SDL names face buttons by position. In libretro's layout (SNES style)
    // A is the right button and B the bottom one.
    SDL_GamepadButton button;
    SDL_GamepadAxis axis = SDL_GAMEPAD_AXIS_INVALID;
    int direction = 0;

    switch (id) {
    case RETRO_DEVICE_ID_JOYPAD_A: button = SDL_GAMEPAD_BUTTON_EAST; break;
    case RETRO_DEVICE_ID_JOYPAD_B: button = SDL_GAMEPAD_BUTTON_SOUTH; break;
    case RETRO_DEVICE_ID_JOYPAD_X: button = SDL_GAMEPAD_BUTTON_NORTH; break;
    case RETRO_DEVICE_ID_JOYPAD_Y: button = SDL_GAMEPAD_BUTTON_WEST; break;
    case RETRO_DEVICE_ID_JOYPAD_L: button = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER; break;
    case RETRO_DEVICE_ID_JOYPAD_R: button = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER; break;
    case RETRO_DEVICE_ID_JOYPAD_START: button = SDL_GAMEPAD_BUTTON_START; break;
    case RETRO_DEVICE_ID_JOYPAD_SELECT: button = SDL_GAMEPAD_BUTTON_BACK; break;
    case RETRO_DEVICE_ID_JOYPAD_UP:
        button = SDL_GAMEPAD_BUTTON_DPAD_UP; axis = SDL_GAMEPAD_AXIS_LEFTY; direction = -1; break;
    case RETRO_DEVICE_ID_JOYPAD_DOWN:
        button = SDL_GAMEPAD_BUTTON_DPAD_DOWN; axis = SDL_GAMEPAD_AXIS_LEFTY; direction = 1; break;
    case RETRO_DEVICE_ID_JOYPAD_LEFT:
        button = SDL_GAMEPAD_BUTTON_DPAD_LEFT; axis = SDL_GAMEPAD_AXIS_LEFTX; direction = -1; break;
    case RETRO_DEVICE_ID_JOYPAD_RIGHT:
        button = SDL_GAMEPAD_BUTTON_DPAD_RIGHT; axis = SDL_GAMEPAD_AXIS_LEFTX; direction = 1; break;
    default:
        return false;
    }

    // The stick goes up to 32767: ignore small movements and drift
    constexpr int deadzone = 16000;

    return std::any_of(m_pads.begin(), m_pads.end(), [&](SDL_Gamepad *pad) {
        return SDL_GetGamepadButton(pad, button)
            || (direction != 0 && SDL_GetGamepadAxis(pad, axis) * direction > deadzone);
    });
}
