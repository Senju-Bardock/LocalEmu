# LocalEmu

A desktop retro console emulator built with C++ , QML and Libretro cores.

## Requirements (Windows)

- Qt 6 (online installer): MinGW 64-bit kit, Qt Multimedia, CMake and Ninja
- [Just](https://github.com/casey/just) (optional)
- Gambatte core:
`gambatte_libretro.dll` (Windows x86_64), from the [libretro buildbot](https://buildbot.libretro.com/nightly/windows/x86_64/latest/)

- mGBA core, for GBA: `mgba_libretro.dll`, from the same place

- melonDS DS, for NDS: `melondsds_libretro.dll`, from the same place

- PCSX ReARMed, for PS1: `pcsx_rearmed_libretro.dll`, from the same place

- PCEE2, for PS2: `pcsx2_libretro.dll`, from the [Libretro library](https://docs.libretro.com/library/pcee2/)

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
| S / A | Triangle / Square | X / Y | X / Y |
| Q / W | L1 / R1 | L / R | L / R |
| E / R | L2 / R2 | ZL / ZR | L2 / R2 (PS1) |
| D / F | L3 / R3 | Stick clicks | L3 / R3 (PS1) |

The first build downloads SDL3, so it needs internet and takes longer.

Controls can be changed in **Settings > Input settings**. They are stored in
`%APPDATA%\LocalEmu` (`inputs.json`, plus named profiles in `profiles/`).

## Library

Press **Add folder** to list your games and click one to play. Pick each core once with
**Choose core**; it is remembered. A `.png` or `.jpg` with the same name as a game is its cover.

## PlayStation

Open the `.cue`, `.chd`, `.pbp` or `.m3u` file of a game. A `.bin` is usually one track of the
disc and is not listed in the library.

A BIOS is optional but improves compatibility: copy your console's BIOS (for example
`scph5501.bin`) to `%APPDATA%\LocalEmu\system`.

The emulated pad is a DualShock. If a game does not switch the sticks on by itself, press
**L1 + R1 + Select** to toggle analog mode.

## PlayStation 2

A BIOS dumped from your own console is **required**: copy it to
`%APPDATA%\LocalEmu\system\pcsx2\bios`.

The game is drawn with the graphics card through OpenGL 3.3. If that is not
available, it is drawn with the CPU. To compare both, set the environment
variable `LOCALEMU_PS2_SOFTWARE=1` to force the CPU.

**Settings → PS2 resolution** draws at 1x, 2x or 4x the console's resolution. It applies
when the game starts, and higher values need more from the graphics card.

The library reads each disc to tell PS1 and PS2 apart. A `.chd` cannot be read that way:
put PS2 `.chd` files in a folder with `ps2` in its name.

## Fast forward

The **Fast Forward** button or **Tab** runs the game faster, x2 by default, keeping the pitch
of the sound. **Settings > Fast Forward**
changes the speed (up to x4) and hides the on-screen label. Heavy games may not reach high speeds.

## Full screen and dark mode

Press **F11** or **Full screen** (also a corner button when the window is maximized) to see only the game; **F11** or
**Esc** goes back. **Settings > Dark Mode** darkens the app.

## Save states

**Save state** and **Load state** keep one snapshot per game. **Settings > State settings**
switches to files of your choice.

## Saves

Save files are stored in `%APPDATA%\LocalEmu\saves`, in one folder per console:
`GameBoy`, `GameBoy Color`, `GameBoy Advance`, `Nintendo DS`, `PlayStation` and
`PlayStation 2` (memory cards).

## Roadmap

- [x] Load a core and show the game
- [x] Sound and synchronization
- [x] Save games
- [x] Gamepads (SDL)
- [x] Configurable controls
- [x] GBA
- [x] NDS
- [x] Save states
- [x] PS1
- [x] PS2 (up to improvements)
- [x] Game Library
- [x] Full screen, fast forward and dark mode

`third_party/libretro.h` comes from libretro-common (MIT license).
