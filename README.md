# stuntcarremake

[![stuntcarremake Linux and macOS build status](https://github.com/ptitSeb/stuntcarremake/actions/workflows/build.yml/badge.svg?branch=master)](https://github.com/ptitSeb/stuntcarremake/actions/workflows/build.yml "stuntcarremake Linux and macOS build status") [![stuntcarremake Windows build status](https://ci.appveyor.com/api/projects/status/3b9bd69a4vsy0eu6/branch/master?svg=true)](https://ci.appveyor.com/project/ptitSeb/stuntcarremake/branch/master "stuntcarremake Windows Build status")

This is a port to Linux & OpenPandora of Stunt Car Racer Remake, a windows remake of the old Stunt Car Racer from the AtariST/Amiga time.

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
libraries to run. It always uses SDL2. Tested on Apple Silicon.

Cmd+Return switches full screen on and off.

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

The web build is written to `docs/index.html`. gl4es is expected at `../gl4es`;
override this with `-DSTUNT_GL4ES_DIR=<path>`.

You can play the Emscripten version, built using
[gl4es](https://github.com/ptitSeb/gl4es) here:
[Web version](http://ptitseb.github.io/stuntcarremake/)

Some code (the OpenAL part) come from Forsaken/ProjectX port by chino.

## Dynamic Window Resizing

Both the Windows and Linux/Emscripten builds support arbitrary window sizes:

- **Resizable window** with automatic aspect ratio preservation (800:480 for widescreen, 4:3 for standard)
- **Dynamic font scaling** - fonts and UI text scale based on window size
- **Dynamic cockpit scaling** - cockpit overlay scales proportionally with window resolution
- **Intelligent positioning** - UI elements maintain proper positioning at any resolution

**Technical Details:**
- Windows uses a Win32 `WM_SIZING` handler; Linux/Emscripten use SDL2 window resize events
- Rendering uses the real DirectX backbuffer or OpenGL drawable dimensions
- The initial window size follows the Windows build: roughly half the desktop size at 16:10
- Base resolutions: 800x480 (widescreen) or 640x480 (standard)
- All scaling factors calculated dynamically from current vs base resolution

**Contributors:** Windows enhancements by omenoid <akaunist@gmail.com> (2025-11-30)

## Controls

Controls are:
On Linux / Windows
 4 Arrows for Turning / Accelerate / Brake
 Space for Boost
 I switches smooth drawing on and off (SDL2 builds, see below)

With a gamepad (Windows, and SDL2 builds)
Buttons are named Xbox style, with the PlayStation names in brackets.
 Left stick for turning (or the D-pad, SDL2 builds)
 Right trigger to accelerate, left trigger or B (Circle) to brake
 A (Cross) for boost
 In the menus (SDL2 builds): D-pad to choose a track, A (Cross) to select and
 start, Start (Options) to pause and resume, Back (Share or Create) for the
 track menu

On Pandora
 DPad Left/Right for turning
 (X) Accelerate
 (B) Brake
 (R) Boost

## Smooth drawing

SDL2 builds can draw at the screen's refresh rate instead of at each physics
step. Each picture is drawn part way between the last two physics steps, so the
picture is about one step (roughly 120 ms) behind the game. The physics and the
50 Hz game tick are not changed. It is off by default: start the game with
`--smooth`, or press I while playing.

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
