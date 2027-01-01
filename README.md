# stuntcarremake

[![stuntcarremake build status](https://github.com/ptitSeb/stuntcarremake/actions/workflows/build.yml/badge.svg?branch=master)](https://github.com/ptitSeb/stuntcarremake/actions/workflows/build.yml "stuntcarremake build status")

This is a port to Linux, macOS, OpenPandora and the web of Stunt Car Racer Remake, a Windows remake of the old Stunt Car Racer from the Atari ST/Amiga time.

## What each build can do

Apart from Windows, the builds use SDL for the window, keyboard and gamepads,
either SDL2 or the older SDL 1.2. The web build always uses SDL2, and so does the
macOS build unless it is built with SDL 3 (see Building).
Linux uses SDL 1.2 unless it is built with `-DSTUNT_SDL2=ON` (see Building).
This README calls the builds that use SDL2 "SDL2 builds". Builds with SDL 3 can do
the same, and also have the hi-res picture (see below).

| | Windows | macOS | Linux, SDL2 | Linux, SDL 1.2 | Web |
| --- | --- | --- | --- | --- | --- |
| Resizable window | Yes | Yes | Yes | No | Yes |
| Gamepad | Yes | Yes | Yes | No | Yes |
| Gamepad in the menus | Yes (untested) | Yes | Yes | No | Yes |
| Gamepad D-pad for turning | No | Yes | Yes | No | Yes |
| Smooth drawing | No | Yes | Yes | No | No |
| Sound volume | No | Yes | Yes | Yes | Yes |
| Hi-res sounds | No | Yes | Yes | Yes | No |
| Settings are saved | Yes (untested) | Yes | Yes | Yes | No |

The other platforms (Pandora, Pyra, ODROID, CHIP) use SDL 1.2 by default.

## Building

The game is built with CMake. Select the target platform with the
`STUNT_PLATFORM` cache variable: `LINUX` (default on desktop), `PANDORA`,
`PYRA`, `ODROID`, `ODROIDN1`, `CHIP` or `MACOS` (default on a Mac).

### Linux

```sh
cmake -S . -B build -DSTUNT_PLATFORM=LINUX -DSTUNT_SDL2=ON
cmake --build build -j
```

Useful options:

- `STUNT_SDL2=ON` uses SDL2 instead of SDL 1.2 (default: SDL 1.2)
- `STUNT_SDL3=ON` uses SDL 3 and SDL3_ttf instead (`libsdl3-dev` and
  `libsdl3-ttf-dev` on Debian and Ubuntu)
- `STUNT_GPU=OFF` leaves the hi-res picture out of an SDL 3 build
- `STUNT_GLES=ON` uses OpenGL ES instead of desktop OpenGL
- `STUNT_32BIT=ON` builds a 32-bit executable
- `-DCMAKE_BUILD_TYPE=Debug|Release|Profile` selects the build configuration
  (default: `Release`)

### macOS

With [Homebrew](https://brew.sh):

```sh
brew install cmake pkg-config sdl2 sdl2_ttf openal-soft glm
export PKG_CONFIG_PATH="$(brew --prefix openal-soft)/lib/pkgconfig"
cmake -S . -B build -DSTUNT_PLATFORM=MACOS
cmake --build build -j
open build/StuntCarRacer.app
```

This makes an app with the data files inside. It still needs the Homebrew
libraries to run. It uses SDL2; for SDL 3, `brew install sdl3 sdl3_ttf` and add
`-DSTUNT_SDL3=ON`. Tested on Apple Silicon.

Cmd+Return switches full screen on and off.

### Shaders

Only needed after changing a file in `shaders/`, which the hi-res picture uses:
`tools/build_shaders.sh` compiles them into `render/gpu/shaders_generated.h`. It
needs glslang, spirv-cross and xxd.

### Windows (Visual Studio)

```sh
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32
cmake --build build --config Release
```

Use `-A x64` for a 64-bit build. The Microsoft DirectX SDK (June 2010) is
required. If CMake cannot find it, set `-DSTUNT_DXSDK_DIR=<sdk root>`. The
generated Visual Studio solution provides `Debug`, `Release` and `Profile`
configurations.

### Emscripten

```sh
emcmake cmake -S . -B build-emscripten -DSTUNT_PLATFORM=EMSCRIPTEN
cmake --build build-emscripten
```

The web build is written to `docs/index.html`; the build creates that directory
itself, and nothing is committed there. gl4es is expected at `../gl4es`;
override this with `-DSTUNT_GL4ES_DIR=<path>`.

You can play the Emscripten version, built using
[gl4es](https://github.com/ptitSeb/gl4es) here:
[Web version](http://ptitseb.github.io/stuntcarremake/)

The published page is built by the workflow on master and deployed to GitHub
Pages, so it is not a file of this repository.

Some code (the OpenAL part) come from Forsaken/ProjectX port by chino.

## Dynamic Window Resizing

The Windows build and the SDL2 builds (see above) support arbitrary window sizes:

- **Resizable window** with automatic aspect ratio preservation (800:480 for widescreen, 4:3 for standard)
- **Dynamic font scaling** - fonts and UI text scale based on window size
- **Dynamic cockpit scaling** - cockpit overlay scales proportionally with window resolution
- **Intelligent positioning** - UI elements maintain proper positioning at any resolution

**Technical Details:**
- Windows uses a Win32 `WM_SIZING` handler; Linux and the web use SDL2 window resize events;
  on macOS the system itself keeps the window's shape, also when zooming it from the title bar
- In full screen on macOS, the picture keeps its shape with black bars at the sides
- Rendering uses the real DirectX backbuffer or OpenGL drawable dimensions
- The initial window size follows the Windows build: roughly half the desktop size at 16:10
- Base resolutions: 800x480 (widescreen) or 640x480 (standard)
- All scaling factors calculated dynamically from current vs base resolution

**Contributors:** Windows enhancements by omenoid <akaunist@gmail.com> (2025-11-30)

## Controls

On Windows, macOS, Linux and the web:

- Arrow keys to turn, accelerate and brake
- Space for boost (Shift too, except on Windows)
- R turns the car round
- P pauses, O resumes
- M goes back to the track menu
- Esc opens the paused menu
- I switches smooth drawing on and off (macOS and Linux SDL2 builds, see below)
- F5 shows the frame rate
- Cmd+Return switches full screen on and off (macOS)

In the menus, the up and down arrows move and Enter or Space chooses. Left and right
(or Enter) change the league and the settings. Esc goes back, and on the main menu it
moves to Quit and then quits (not on the web). The paused menu can turn the car round,
start the race again or go back to the track menu. The keys 1 to 8, S, L and M still
work as well.

The main menu has a page of settings, which are saved (see below).

Damage shows as a crack and holes along the top of the cockpit. With "Damage wrecks the
car" on the settings page, or `--wreck` (not on Windows or the web), it counts, as on the Amiga: it lasts for the whole
race, also when the car is put back on the track, and if the crack reaches the
other side the car is wrecked and the race is lost.

With "Crane" on the settings page, or `--crane` (not on Windows or the web), a crane puts the car on the track, as on
the Amiga: it lifts the car from beside the track and swings it over the road. At the
start of a race it drops the car by itself, and the opponent waits for that. When the
car has come off the track, press boost to drop it.

With a gamepad (Windows, and the SDL2 builds: see "What each build can do").
Buttons are named Xbox style, with the PlayStation names in brackets.

- Left stick for turning (or the D-pad, SDL2 builds)
- Right trigger to accelerate, left trigger or B (Circle) to brake
- A (Cross) for boost
- In the menus: D-pad or left stick to move, A (Cross) to choose,
  B (Circle) to go back
- Start (Options) to pause and resume, Back (Share or Create) for the track menu

On Pandora:

- D-pad left/right for turning
- (X) Accelerate
- (B) Brake
- (R) Boost

## Smooth drawing

The macOS and Linux SDL2 builds can draw at the screen's refresh rate instead
of at each physics step. Each picture is drawn part way between the last two
physics steps, so the picture is about one step (roughly 120 ms) behind the
game. The physics and the 50 Hz game tick are not changed. It is off by
default: switch it on on the settings page, start the game with `--smooth`, or press I
while playing.

## Hi-res picture

The macOS and Linux builds with SDL 3 have a second way of drawing the game, on the
GPU with Metal or Vulkan: a sky with clouds and mountains, fields with trees, hedges and
farms, asphalt with rubber where the cars drive, and shadows, with detailed cars and a 3D
cockpit. The game itself is the same. Start it with:

```sh
build/stuntcarracer --renderer=hires
```

or, on macOS:

```sh
open build/StuntCarRacer.app --args --renderer=hires
```

It can also be chosen with "Renderer" on the settings page, which needs a restart; there,
"Hi-res models" also turns the detailed car and cockpit on or off. The command line comes
first, over the saved setting.

During a race it always draws at the screen's refresh rate, as smooth drawing does, and
each track has its own scenery, so I, F4 and the "Smooth drawing" and "Scenery" settings
are not used. The classic picture is the default, and is used if there is no driver for
Metal or Vulkan.

On the cockpit's dashboard, from the left:

- the time of this lap and, below it, your last one
- the engine's revs
- the lap, the boost that is left, and how far ahead or behind the opponent is; then the speed
- how fast the game runs (F9 and F10): straight up is normal
- the height above the ground, with red for higher than the track's highest road

The lights above it show the damage: a row for the crack in the frame, and one for the holes.

The car and the cockpit are in `Models/`, with the Blender files they are made from
(see [Models/README.md](Models/README.md)).

## Hi-res sounds

The macOS and Linux builds have a second set of sounds, made while you play instead of
taken from recordings: a V8 engine that follows the revs and the accelerator, landings,
crashes, skids, scraping along the edge of the track, gravel and wind. The opponent's
engine is heard from the side it is on. The original sounds are the default: choose the
new ones with "Sounds" on the settings page, or start the game with `--audio=hires`.

## Saved settings

The settings page, the scenery (F4), smooth drawing (I), and the last track and league
are saved in a text file as soon as they change:

- macOS: `~/Library/Application Support/StuntCarRacer/settings.txt`
- Linux: `~/.config/stuntcarracer/settings.txt` (or in `$XDG_CONFIG_HOME`)
- Windows: `%APPDATA%\StuntCarRacer\settings.txt`

On the web they last until the page is closed. Options such as `--wreck` count for that
game only and are not saved. Delete the file to go back to the normal settings.

[![Play on Youtube](https://img.youtube.com/vi/qKTFntQtG6E/0.jpg)](https://www.youtube.com/watch?v=qKTFntQtG6E)

Here is a video on StuntCarRemake running on the OpenPandora

Original project is here: http://sourceforge.net/projects/stuntcarremake/

## Licence

The code of this project - its sources, build files and packaging - is licensed
under the [GNU Lesser General Public License version 3](https://www.gnu.org/licenses/lgpl-3.0.html),
or at your option any later version (`LGPL-3.0-or-later`). See
[LICENSE](LICENSE) for the full text.

That grant does not cover the game's own content (`Bitmap/`, `Sounds/`,
`Tracks/`, the icons and the disassembly kept in `Reference only/`), nor the
third-party components the port carries with it: the Microsoft DXUT framework
in `Common/`, `stb_image.h`, the DejaVu font, and the OpenAL code adapted from
the Forsaken/ProjectX port by chino. It also does not reach the text inherited
from the unlicensed SourceForge release this port started from - only the work
added here since. See [THIRD-PARTY.md](THIRD-PARTY.md) for the item-by-item list.
