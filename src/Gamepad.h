#pragma once

#include <SDL3/SDL.h>

#include <QString>

#include <vector>

// Reads any connected gamepad through SDL.
// Inputs are named with text so they can be saved to a file:
// "b:south" is a button, "a:lefty:-" is a stick pushed towards one side.
class Gamepad
{
public:
    Gamepad();
    ~Gamepad();

    Gamepad(const Gamepad &) = delete;
    Gamepad &operator=(const Gamepad &) = delete;

    void poll();                               // handles plug/unplug and reads the state
    bool isDown(const QString &input) const;   // is that input held on any pad?
    QString firstDown() const;                 // empty when nothing is touched
    int stick(SDL_GamepadAxis axis) const;     // -32768 to 32767, 0 at rest

private:
    std::vector<SDL_Gamepad *> m_pads;
    bool m_ready = false;
};
