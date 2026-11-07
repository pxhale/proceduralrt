# AGENTS.md

## What this is

Single-binary C++17 / OpenGL 4.5 ray-traced game engine with a Hammer-inspired
level editor. All engine GLSL lives inside `src/Renderer.cpp` and `src/Editor.cpp`
as raw string literals; there are no `.glsl` files. Procedural materials are
generated at startup by `TextureGenerator` (`src/TextureGen.cpp`). Dear ImGui is
vendored in `external/imgui` and supplies the editor UI.

## Build / verify

- `./run.sh` — configure Release in `build/`, build, then launch from the repo
  root. Needs OpenGL 4.5.
- Compile check:
  ```sh
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
  cmake --build build -j"$(nproc)"
  ```
- Headless map check (no window):
  ```sh
  ./build/ProceduralRT --validate maps/playground.rtmap
  ./build/ProceduralRT --validate maps/doom3_room.rtmap
  ```
- Graceful shutdown smoke test (also verifies GL teardown):
  ```sh
  xvfb-run -a -s '-screen 0 1280x720x24' ./build/ProceduralRT --frames 5
  ```
- There are no unit tests, lint configs, or CI. Warnings are enabled:
  `-Wall -Wextra -Wno-unused-parameter`.
- GLSL is compiled at runtime, so a successful C++ build does not validate the
  shaders. `glslangValidator` is available in this environment if needed.
- Runtime smoke tests and screenshots are possible under software OpenGL:
  ```sh
  env __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
      LIBGL_ALWAYS_SOFTWARE=1 MESA_LOADER_DRIVER_OVERRIDE=llvmpipe \
      GALLIUM_DRIVER=llvmpipe \
      xvfb-run -a -s '-screen 0 1280x720x24' ./build/ProceduralRT -e
  ```
  `xdotool` and ImageMagick `import` are available for scripted input and
  screenshots. Expect ~3 FPS with llvmpipe; movement uses clamped `dt`, so game
  time is slow at that frame rate.
- Binary is `build/ProceduralRT`. Ignore stale artifacts in `build/` from older
  targets (`ProceduralEditor`, `librtcore.a`, `libimgui.a`); the current
  `CMakeLists.txt` builds only `ProceduralRT`.

## Architecture

- Flow: `main.cpp` → `Engine::init` (SDL, GL 4.5 core, GLEW, ImGui) →
  `MapFile::load`/`createDefaultMap` → `MapFile::compileLevel` →
  `Renderer::loadScene` → `Engine::run`.
- Authoring data lives in `MapData` (`src/MapFile.h`): axis-aligned `Brush`
  values with six independent face materials, `MapQuad` values, lights, spawn and
  `Environment`. `MapFile::compileLevel` turns it into a `Level` (`src/Scene.h`).
- `Level` is not a mesh. It is a list of ray-traced planar quads (`Surface`:
  position + edges + normal), a list of `SolidBox` AABBs for player collision, a
  light list, environment settings, and room bounds. Brushes compile to all six
  faces (+X, -X, +Y, -Y, +Z, -Z). The room shell is compiled by `Level::addRoom`.
- `Player::collideAndSlide` uses the room bounds plus the `Level::solids` AABBs
  (radius-height AABB, minimum-penetration resolution, step-up, sub-stepping).
  Collision is independent of material IDs.
- GPU layouts:
  - `GPUPlane` ↔ `Plane` in `g_computeSrc`, 96 bytes (4×vec4 + mat + 3 floats +
    vec4 emissive).
  - `GPULight` ↔ `Light`, 80 bytes (5×vec4): position/type, direction/range,
    colour/intensity, radius/cosines/softness, flags.
  - `GPUMaterial` ↔ `Material`, 32 bytes.
  Use `static_assert`s in `Renderer.h`; update CPU and GLSL together.
- Materials are indices into an sRGB `GL_TEXTURE_2D_ARRAY` with
  `kNumMaterials` (currently 11) layers. The compute shader has
  `MAX_MATERIALS = 11`. Adding a material requires:
  1. a `TextureGenerator` function and `kNumMaterials` update,
  2. an upload slot in `Renderer::generateTextures`,
  3. a `MatDef` in `Renderer.cpp` and `MAX_MATERIALS` in the shader,
  4. entries in `Editor.cpp` (`kMaterialNames`, swatches, preview switch).
- Rendering: compute shader writes HDR `RGBA16F` colour and linear depth `R32F`.
  The full-screen pass adds bloom, exposure, ACES tone mapping, vignette and
  gamma. The editor's line shader samples the depth image to occlude its 3D
  overlay. `Renderer::resize` recreates both textures.
- Editor (`src/Editor.*`): ImGui UI built in `drawUI` between `NewFrame` and
  `Render`; three orthographic panes (top/front/side) plus the ray-traced 3D
  background; 3D overlay lines; copy-based undo/redo snapshots; map save/load;
  playtest request. `Engine` consumes `consumeMapDirty()`, recompiles the map,
  and re-uploads the scene whenever geometry/lights/environment change.
- Light types: point = 0, spot = 1, sun = 2. Sun direction is the direction the
  light travels; the shader uses `L = -direction`. Spot cones are stored as
  cosines.
- `Engine` modes: `Play` and `Edit`. Play captures the mouse and updates
  `Player`; Edit shows ImGui, frees the cursor and updates the editor fly camera.
  `Tab`/`F5` toggle modes; entering play recompiles and spawns at the map spawn.
- Map paths and editor file dialogs are relative to the repo root; `run.sh`
  changes to the repo root before launching.

## Gotchas

- GL teardown order matters: `Engine::shutdown` calls `Editor::shutdown` and
  `Renderer::shutdown` and `ImGui_Impl*_Shutdown` **before** deleting the GL
  context. Do not let member destructors call raw GL after the context is gone.
- ImGui shortcuts must check `io.WantTextInput` (not `WantCaptureKeyboard`) so
  editor hotkeys work while a window is focused but no text field is active.
- `Engine::applyMap` must not overwrite `m_mapPath`; path changes are synced from
  `Editor::mapPath()` in the edit-mode update.
- The editor saves light point/spot lines with optional `range softness` fields;
  `MapFile` distinguishes old and new v2 token counts. Keep both parse paths.
- Brush v2 lines have 15 floats + solid; v1 lines have 9 floats + optional
  roughness. Do not reorder face materials or UV fields.
- The compute shader cannot use implicit derivatives; texture sampling uses
  manual `textureLod` based on distance. Keep the manual LOD path when editing
  the shader.
- `TextureGenerator` data is authored as sRGB bytes; the texture array is
  `GL_SRGB8`. The renderer outputs linear HDR and the post pass gamma-encodes.
- The window title is generated in `Engine::updateTitle`; the old "DOOM 3
  Raytraced" title is gone.
- Keep `.rtmap` files parseable with `--validate`; `maps/playground.rtmap` is the
  best showcase of light types and per-face materials.
