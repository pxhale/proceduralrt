# AGENTS.md

## What this is

Single-binary C++17 / OpenGL raytraced FPS demo. There are no external assets: all GLSL lives in `src/Renderer.cpp` as raw string literals (`g_computeSrc`, `g_vsSrc`, `g_fsSrc`) — there are no `.glsl` files. PBR textures are generated at startup by `TextureGenerator` (`src/PerlinNoise.cpp`).

## Build / verify

- `./run.sh` — configure Release in `build/`, build, then launch. Needs a display and OpenGL 4.5; there is no headless mode.
- Compile-only check (the only automated verification):
  ```sh
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
  cmake --build build -j"$(nproc)"
  ```
- Binary is `build/ProceduralRT`. There are no tests, lint/format configs, or CI.
- GLSL is compiled only at runtime; a successful build does not validate shader code. Runtime GLSL errors go to stderr.
- Warnings are enabled: `-Wall -Wextra -Wno-unused-parameter`.

## Architecture

- Flow: `main.cpp` → `Engine::init` (SDL window, GL 4.5 core context, GLEW) → `Level::createDoom3Room()` → `Renderer::loadScene()` → `Engine::run()` loop.
- The scene is not a triangle mesh. A `Level` is a list of planar quads (`Surface`: origin + `edge1`/`edge2` + normal); the compute shader intersects those planes directly. Add geometry via `Level::addPlane` / `addBox` / `addRoom` in `src/Scene.cpp`.
- `Level::addBox` emits only its 4 side faces (no top/bottom). The room shell and player bounds come from `Level`'s `floorY`/`ceilingY`/`bounds*` fields, not from the surfaces.
- Geometry and lights are uploaded as SSBOs using `GPUPlane` / `GPULight` (`src/Renderer.h`). Their memory layout must match the `Plane` / `Light` structs in `g_computeSrc` under std430 — update both together and preserve vec4 alignment.
- Material IDs are hardcoded indices into a 5-layer texture array, in upload order: `0` concrete, `1` metal floor, `2` ceiling, `3` pillar metal, `4` accent. Adding a material requires a new `TextureGenerator` function, a new `Renderer::generateTextures` slot, and updating `numLayers`; keep IDs in sync with `Scene.cpp`.
- Collision is independent of rendering: `Player::collideAndSlide` uses the `Level` bounds for the room shell and treats only surfaces with material ID `3` or `4` as solid obstacles. New blocking geometry must use those IDs (or the collision code must change).
- Per-frame constants live in `Renderer::render` (ambient color/intensity, flashlight color/intensity/cone). Light intensity travels in `GPULight.col.w`.

## Gotchas

- `build/` is gitignored and contains stale artifacts from removed targets (`ProceduralEditor`, `librtcore.a`, `libimgui.a`). Do not infer architecture from it; the current `CMakeLists.txt` builds only `ProceduralRT`.
- The context requests OpenGL 4.5 core and shaders are `#version 450 core`; do not lower this without changing both.
- The window title is "DOOM 3 Raytraced", unrelated to the repo name — this is expected.
- On resize, `Engine` updates the viewport and `Renderer::resize` recreates the output texture; keep those paths together.
