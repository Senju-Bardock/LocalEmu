#pragma once

#include <SDL3/SDL.h>

#include <vector>

// Reads any connected gamepad through SDL and answers in libretro terms
class Gamepad
{
public:
    Gamepad();
    ~Gamepad();

    Gamepad(const Gamepad &) = delete;
    Gamepad &operator=(const Gamepad &) = delete;

    void poll();                          // handles plug/unplug and reads the state
    bool isPressed(unsigned id) const;    // id is a RETRO_DEVICE_ID_JOYPAD_*

private:
    std::vector<SDL_Gamepad *> m_pads;
    bool m_ready = false;
};
