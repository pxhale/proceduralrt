# ProceduralRT

A compact **C++17 / OpenGL 4.5 ray-traced game engine** with a
Hammer-inspired level editor. Geometry is described as planar quads and axis-
aligned brushes, lit with a physically based cook-torrance shader, and rendered
entirely by a GPU compute shader. Textures are generated at startup, and levels
are stored in a small human-readable `.rtmap` format.

The project started as a single-room DOOM 3-style demo. It now has a real map
document, an in-engine construction editor, HDR lighting/post-processing, a
procedural material library, and AABB-based player collision.

### Where the name comes from

**ProceduralRT** is a contraction of **procedural** and **RT** (*ray tracing*).
The original demo generated all of its PBR textures at startup with Perlin noise
and rendered the scene with a GPU ray-tracing compute shader, so the name
described both halves of the renderer. Those ideas still define the engine:
materials are generated procedurally, level geometry is built from simple
procedural primitives, and every frame is ray-traced rather than rasterized from
a triangle mesh.

![The Hammer-inspired level editor](screenshot_editor.png)

![Playing the default map](screenshot.png)

## Highlights

- **Hammer-inspired editor** (`Tab`) — a free-fly 3D view backed by top/front/side
  orthographic construction views, a world outliner, a property inspector, a
  material palette, direct brush move/resize, light placement, undo/redo, and
  save/load.
- **`.rtmap` map format** — human-readable versioned text maps with per-face
  brush materials, quads, point/spot/sun lights, environment settings, and a
  player spawn. Version 1 maps still load.
- **Lighting** — windowed inverse-square falloff, source radius, per-light range,
  spot cones, directional sun lights, penumbra soft shadows, GGX specular,
  energy-conserving diffuse, hemispheric ambient with ray-traced AO, emissive
  surfaces, flashlight flicker, HDR bloom, ACES tone mapping, exposure, and fog.
- **Materials** — 11 procedural material layers (512²) generated at startup:
  concrete, metal floor, ceiling tile, brushed metal, painted metal, rusted
  metal, brick, wood, hazard stripes, steel panels, and an emissive light panel.
  Textures use sRGB sampling, mipmaps, anisotropic filtering, and manual distance
  LOD inside the compute shader plus procedural normal/roughness detail.
- **Physics** — sub-stepped player movement with AABB brush collision, step-up,
  jumping, and room bounds.
- **Single self-contained binary** — no external asset files are required; Dear
  ImGui is vendored under `external/imgui`.

## Requirements

- A GPU/driver that supports **OpenGL 4.5** (shaders are `#version 450`)
- CMake 3.16 or newer and a C++17 compiler
- SDL2, GLEW, and GLM

Ubuntu/Debian:

```sh
sudo apt install build-essential cmake libsdl2-dev libglew-dev libglm-dev
```

Arch Linux:

```sh
sudo pacman -S base-devel cmake sdl2 glew glm
```

## Build and run

```sh
./run.sh
```

or manually:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
./build/ProceduralRT
```

Useful invocations:

```sh
./build/ProceduralRT --editor maps/playground.rtmap   # open the editor on a map
./build/ProceduralRT maps/playground.rtmap            # play a map directly
./build/ProceduralRT --validate maps/playground.rtmap # headless parse/compile check
./build/ProceduralRT --frames 5                       # smoke test: quit after 5 frames
./build/ProceduralRT --help
```

`--validate` parses a map and compiles it to scene data without opening a window,
which is the quickest way to check a hand-edited map.

## Play controls

| Input | Action |
| --- | --- |
| `WASD` | Move |
| Mouse | Look |
| `Space` | Jump |
| `F` | Toggle flashlight |
| `Tab` / `F5` | Toggle editor / playtest |
| `Esc` | Release or recapture the mouse |
| `F3` | Toggle debug telemetry |

## Editor controls

### Camera and viewports

| Input | Action |
| --- | --- |
| `RMB` in the 3D view | Mouse-look while held |
| `WASD` + `Space`/`C` | Fly the editor camera while the 3D view is active |
| `Shift` | Fly faster |
| `RMB` / `MMB` in an ortho view | Pan that view |
| Mouse wheel in an ortho view | Zoom around the cursor |
| `F` | Fit all orthographic views to the map |

### Tools and selection

| Input | Action |
| --- | --- |
| `1` / `V` | Select tool |
| `2` / `B` | Create-brush tool |
| `3` / `J` | Create-light tool |
| `LMB` on a brush | Select it |
| `Ctrl`/`Shift` + `LMB` | Add/remove from the selection |
| `LMB` drag a selected brush | Move it in the active ortho plane |
| `LMB` drag a corner handle | Resize the selected brush |
| `LMB` drag with the brush tool | Create a brush (top view uses the Height value) |
| `LMB` with the light tool | Place a point light |
| `Del` / `Backspace` | Delete selection |
| `Ctrl+D` | Duplicate selection |
| `Ctrl+A` | Select all brushes |
| `Arrows` / `PageUp` / `PageDown` | Nudge the selection |
| `[` / `]` | Decrease/increase grid snap |

### Editing and files

| Input | Action |
| --- | --- |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Ctrl+S` / `Ctrl+Shift+S` | Save / save as |
| `Ctrl+O` | Open map dialog |
| `Ctrl+N` | New empty map |
| `Ctrl+R` | Reload map from disk |
| `M` | Cycle material (brush) / colour preset (light) |
| `P` | Move the player spawn to the editor camera |
| `Esc` | Clear the selection |

The right-hand inspector edits the selected brush's position, size, six face
materials, UV scale, roughness, and collision flag. With a light selected it
edits type, position/direction, colour, intensity, source radius, range, spot
cones, shadow softness, flicker, and enabled state. With nothing selected it
edits room bounds, ambient/fog/exposure/bloom, and the player spawn.

The material palette applies a material to all faces of the selected brushes, or
to one face after a face combo has been focused. With no brush selected it sets
the default material for newly created brushes.

## The `.rtmap` format

A map is ASCII text. Whitespace separates fields; `#` starts a comment. The
first non-comment line must be `rtmap 1` or `rtmap 2`. The shipped maps use
version 2.

```text
rtmap 2

room -10 0 -8 10 5 8

settings ambient 0.07 0.08 0.11 0.14
settings fog 0.004 0.004 0.008 0.006
settings exposure 0.85
settings bloom 0.12 1.0

# brush min(xyz) max(xyz) faces(+X -X +Y -Y +Z -Z) uvU uvV roughness solid
brush -4.75 0 -2.75 -3.25 5 -1.25 3 3 3 3 3 3 2 5 0.3 1

# quad position edge1 edge2 material uvU uvV roughness emissive(rgb)
quad -8 4.97 -2 5 0 0 0 0 4 10 2.5 2 0.35 4 12 24

# light point x y z rgb intensity radius range softness castShadow flicker
light point 0 4.5 0 1 0.62 0.28 70 0.6 0 1 1 0

# light spot x y z dir(xyz) rgb intensity radius innerDeg outerDeg range softness castShadow flicker
light spot 0 4.75 0 0 -1 0 1 0.72 0.42 30 0.35 18 42 0 1 1 0

# light sun dir(xyz) rgb intensity softness castShadow flicker
# light sun -0.4 -1 -0.2 1 0.95 0.85 3 1 1 0

spawn 0 0.05 -6 0
```

- Brush face material order is `+X, -X, +Y, -Y, +Z, -Z`.
- Quads are free-standing planes; the normal comes from
  `normalize(cross(edge1, edge2))`. Use them for light panels and decals.
- `room` defines the inner shell and the player's outer bounds.
- Version 1 maps use a single brush material and untyped point lights; the loader
  upgrades them in memory and saves as version 2.

### Material IDs

| ID | Material | ID | Material |
| --- | --- | --- | --- |
| 0 | Concrete | 6 | Brick |
| 1 | Metal floor | 7 | Wood planks |
| 2 | Ceiling tile | 8 | Hazard stripe |
| 3 | Brushed metal | 9 | Steel panel |
| 4 | Painted metal | 10 | Light panel |
| 5 | Rusted metal | | |

## Architecture

```text
main.cpp
  └─ Engine ......................... SDL window, GL context, ImGui, main loop
       ├─ Renderer .................. compute ray tracer, HDR post, depth
       ├─ Player .................... movement + AABB collision
       ├─ MapFile ................... .rtmap load/save + Level compilation
       │    └─ Level ................ surfaces, solid boxes, lights, environment
       ├─ Editor .................... ImGui UI, ortho views, 3D overlay, undo
       │    └─ MapData .............. brushes, quads, lights, spawn, environment
       └─ TextureGen / PerlinNoise .. procedural material arrays
```

The renderer writes linear HDR colour (`RGBA16F`) and linear view depth
(`R32F`) to two images. The full-screen post shader adds cheap bloom, applies
exposure, ACES tone mapping, a vignette, and gamma. The editor samples the depth
image in its line shader so its 3D grid, bounds, light gizmos, and selection
boxes are correctly occluded by the ray-traced scene.

Geometry is uploaded as an SSBO of `GPUPlane` values; lights are a second SSBO of
`GPULight` values and materials a third of `GPUMaterial`. The CPU structs in
`src/Renderer.h` and the std430 structs inside `g_computeSrc` must stay in sync.

## Current limitations

- Brushes are axis-aligned boxes; there is no CSG carving/vertex editing yet.
- The renderer is a plane ray tracer, not a triangle rasterizer or mesh pipeline.
- One local player, no networking, audio, scripting, or asset import pipeline.
- Everything is rendered each frame; very large maps will eventually want
  acceleration structures.

## License

MIT — see [LICENSE](LICENSE). Dear ImGui is vendored under
`external/imgui` under its own MIT license (`external/imgui/LICENSE.txt`).
