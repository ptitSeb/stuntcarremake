# Third-party components in Stunt Car Racer Remake

The project's own code is licensed under the GNU Lesser General Public License
version 3 or later (`LGPL-3.0-or-later`); see [LICENSE](LICENSE). This page
lists everything in the repository that is **not** covered by that licence, or
that carries an additional notice.

## Not covered by the project licence

| Path | Origin | Status |
| --- | --- | --- |
| `Common/DXUT*.cpp`, `Common/DXUT*.h`, `Common/DXUTenum.*`, `Common/DXUTgui.*`, `Common/DXUTmisc.*`, `Common/DXUTsound.*`, `Common/DXUTMesh.*`, `Common/DXUTRes.*`, `Common/DXUTSettingsDlg.*`, `Common/dxstdafx.*` | DXUT framework shipped with the Microsoft DirectX SDK samples | © Microsoft Corporation ("Copyright (c) Microsoft Corporation. All rights reserved."). Redistribution terms come from the SDK's sample terms, not from LGPL. Keep those headers intact. |
| `Common/DXUT (original).cpp` | Unmodified snapshot of the SDK's DXUT, kept for comparison with the local changes | Same as above. |
| `Common/*.sln`, `Common/*.vcproj`, `Common/directx.ico`, `Common/stunt.ico` | Sample project files from the upstream release | Inherited, not relicensed. |
| `stb_image.h` | stb_image v2.22 by Sean Barrett (http://nothings.org/stb) | Public domain. |
| `render/gpu/third_party/cgltf.h` | cgltf v1.15 by Johannes Kuhlmann (https://github.com/jkuhlmann/cgltf), which reads the hi-res picture's models | MIT licence; the notice is at the end of the file. |
| `Models/*` | The hi-res picture's car and cockpit, their Blender files and the scripts that build them | The project's own work, under LGPL-3.0-or-later like the code. |
| `DejaVuSans-Bold.ttf` | DejaVu font, see [LICENSE-DejaVu](LICENSE-DejaVu) | © Bitstream (Bitstream Vera) and © Tavmjong Bah (Arev glyphs); DejaVu's own changes are public domain; no embedding restrictions. |
| `Sounds/*.wav` | Samples used by the Windows audio path (`wavefunctions.cpp`) and by the original game | Game audio remains © its rights holders. |
| `Bitmap/*.bmp`, `Bitmap/*.png`, `Tracks/*.bin`, `StuntCarRacer.jpg`, `icon.png`, `icon48.png`, `icon256.png` | Graphics derived from, or in the style of, the Amiga/Atari ST game *Stunt Car Racer* (Digital Image Design / Ocean) | Not licensed by this project; shipped so the port can run the original data. |
| `Reference only/StuntCarRacer.s` | Disassembly of the Amiga original | Reference material only. Not code, not licensed. |
| `resource.h`, `StuntCarRacer.rc`, `StuntCarRacer.aps`, `StuntCarRacer.manifest`, `StuntCarRacer_2008.*`, `StuntCarRacer_2022.*` | Generated or maintained by Microsoft Visual Studio tooling, inherited from the 2012 upstream | Not relicensed; `resource.h` in particular is a Visual Studio-generated include. |
| `docs/index.*` (no longer committed) | The Emscripten build output, now built and published by the workflow | A build artifact of the licensed sources, carrying `Bitmap/`, `Sounds/`, `Tracks/` and the font inside `index.data`. |

## Covered by LGPL-3.0-or-later

Every `.cpp`/`.h` in the repository root, plus `CMakeLists.txt`,
`Makefile.old` and `template.html`, carries an SPDX header. Two caveats:

* **Adapted third-party approach.** `sound_openal.cpp` and the DX-to-OpenGL
  layer in `dx_linux.h` follow the OpenAL and graphics code of the
  Forsaken/ProjectX port by *chino*, credited in `README.md`. No licence is
  stated in-tree for that upstream; verify its terms before redistributing
  those portions.
* **Upstream-derived game logic.** `3D_Engine.*`, `Backdrop.*`, `Car.*`,
  `Car_Behaviour.*`, `Opponent_Behaviour.*`, `Track.*`, `wavefunctions.*`,
  `StuntCarRacer.*` descend from the unlicensed SourceForge *StuntCarRemake*
  source (see below). The SPDX header is a grant over the changes and
  additions made in this repository, not over the text inherited from that
  upstream.

## Upstream provenance and contributions

* `75ec181` (2012-05-03, Andrew Copland) — "Initial commit of sourcecode
  supplied to me by Daniel Vernon", the SourceForge *StuntCarRemake* release
  (http://sourceforge.net/projects/stuntcarremake/). Published without a
  licence, so no grant can be inferred from it.
* `XBOXController.cpp` / `XBOXController.h` were contributed to this repository
  by Andrew Copland in 2012 (`613e56e`, `8354926`) without an explicit licence
  grant.
* Later contributions (ptitSeb, omenoid, rajdakin, vanfanel, fiftydinar,
  monekyx-net, Andrew Copland) are offered under `LGPL-3.0-or-later`. New
  contributions should state that grant in the commit message or pull request;
  contributions predating this licence carry no explicit grant and are
  licensed by their own authors.
