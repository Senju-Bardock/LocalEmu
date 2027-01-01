#include "Gamepad.h"

#include <QDebug>
#include <QStringList>

#include <algorithm>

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

bool Gamepad::isDown(const QString &input) const
{
    const QStringList parts = input.split(':');
    if (parts.size() < 2)
        return false;

    // The stick goes up to 32767: ignore small movements and drift
    constexpr int deadzone = 16000;
    const QByteArray name = parts[1].toUtf8();

    if (parts[0] == "b") {
        const SDL_GamepadButton button = SDL_GetGamepadButtonFromString(name.constData());
        return std::any_of(m_pads.begin(), m_pads.end(), [&](SDL_Gamepad *pad) {
            return SDL_GetGamepadButton(pad, button);
        });
    }

    const SDL_GamepadAxis axis = SDL_GetGamepadAxisFromString(name.constData());
    const int direction = parts.value(2) == "-" ? -1 : 1;
    return std::any_of(m_pads.begin(), m_pads.end(), [&](SDL_Gamepad *pad) {
        return SDL_GetGamepadAxis(pad, axis) * direction > deadzone;
    });
}

int Gamepad::stick(SDL_GamepadAxis axis) const
{
    constexpr int drift = 4000;   // a resting stick is rarely at exactly 0
    for (SDL_Gamepad *pad : m_pads) {
        const int value = SDL_GetGamepadAxis(pad, axis);
        if (value > drift || value < -drift)
            return value;
    }
    return 0;
}

QString Gamepad::firstDown() const
{
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i) {
        const auto button = static_cast<SDL_GamepadButton>(i);
        const QString input = QString("b:") + SDL_GetGamepadStringForButton(button);
        if (isDown(input))
            return input;
    }
    for (int i = 0; i < SDL_GAMEPAD_AXIS_COUNT; ++i) {
        const auto axis = static_cast<SDL_GamepadAxis>(i);
        const QString base = QString("a:") + SDL_GetGamepadStringForAxis(axis);
        for (const char *side : {":+", ":-"}) {
            if (isDown(base + side))
                return base + side;
        }
    }
    return QString();
}
