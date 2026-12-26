# LocalEmu

A desktop retro console emulator built with C++ , QML and Libretro cores.

## Requirements (Windows)

- Qt 6 (online installer): MinGW 64-bit kit, Qt Multimedia, CMake and Ninja
- [Just](https://github.com/casey/just) (optional)
- Gambatte core:
`Gambate_libretro.dll` (Windows x86_64), from the [libretro buildbot](https://buildbot.libretro.com/nightly/windows/x86_64/latest/)

## Build and Run

The easiest way: open `CMakeLists.txt` in the Qt Creator and press Run.

With `just`, fromthe "Qt (MinGW)" terminal in the Start Menu (CMake, Ninja and the compiler must be on the PATH):

		just run

## Controls

| Key | Button |
|---|---|
| Arrows | D-pad |
| X / Z | A / B |
| Enter | Start |
| Backspace | Select |

## Roadmap

- [x] Load a core and show the game
- [x] Sound and synchronization
- [x] Save games
- [ ] Gamepads (SDL)
- [ ] GBA, PS1 and NDS
- [ ] Game Library

`third_party/libretro.h` comes from libretro-common (MIT license).
