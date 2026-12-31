# LocalEmu

A desktop retro console emulator built with C++ , QML and Libretro cores.

## Requirements (Windows)

- Qt 6 (online installer): MinGW 64-bit kit, Qt Multimedia, CMake and Ninja
- [Just](https://github.com/casey/just) (optional)
- Gambatte core:
`gambatte_libretro.dll` (Windows x86_64), from the [libretro buildbot](https://buildbot.libretro.com/nightly/windows/x86_64/latest/)

- mGBA core, for GBA: `mgba_libretro.dll`, from the same place

- melonDS, for NDS: `melondsds_libretro.dll`, from the same place

## Build and Run

The easiest way: open `CMakeLists.txt` in Qt Creator and press Run.

With `just`, from the "Qt (MinGW)" terminal in the Start Menu (CMake, Ninja and the compiler must be on the PATH):

		just run

## Controls

| Key | DualSense | Switch Pro | Button |
|---|---|---|---|
| Arrows | D-pad / left stick | D-pad / left stick | D-pad |
| X / Z | Circle / Cross | A / B | A / B |
| Enter | Options | + | Start |
| Backspace | Create | - | Select |

The first build downloads SDL3, so it needs internet and takes longer.

Controls can be changed in **Input settings**. They are stored in
`%APPDATA%\LocalEmu` (`inputs.json`, plus named profiles in `profiles/`).

## Library

Press **Add folder** to list your games and click one to play. Pick each core once with
**Choose core**; it is remembered. A `.png` or `.jpg` with the same name as a game is its cover.

## Saves

Save files are stored in `%APPDATA%\LocalEmu\saves`, in one folder per console:
`GameBoy`, `GameBoy Color` and `GameBoy Advance`.

## Roadmap

- [x] Load a core and show the game
- [x] Sound and synchronization
- [x] Save games
- [x] Gamepads (SDL)
- [x] Configurable controls
- [x] GBA
- [~] PS1 and NDS (for now, only NDS works)
- [x] Game Library

`third_party/libretro.h` comes from libretro-common (MIT license).
