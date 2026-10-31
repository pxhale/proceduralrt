# AGENTS.md

## What this is

Single-binary C++17 / OpenGL raytraced FPS demo. There are no external assets: all GLSL is embedded in `src/Renderer.cpp` as raw string literals (`g_computeSrc`, `g_vsSrc`, `g_fsSrc`) — there are no `.glsl` files. Procedural PBR textures are generated at startup by `TextureGenerator` (`src/PerlinNoise.cpp`).

## Build / verify

- `./run.sh` — configure Release in `build/`, build, then launch. Needs a display and OpenGL 4.5; it cannot run headless.
- Compile-only check (the only automated verification):
  ```sh
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
  cmake --build build -j"$(nproc)"
  ```
- Binary is `build/ProceduralRT`. There are no tests, lint/format configs, or CI.
- Shaders compile only at runtime; GLSL errors appear on stderr when the app starts.
- `build/` is gitignored and currently contains stale artifacts from removed targets (`ProceduralEditor`, `librtcore.a`, `libimgui.a`). Do not infer architecture from it; clean-reconfigure if CMake targets look wrong.
- Warnings are enabled: `-Wall -Wextra -Wno-unused-parameter`.

## Architecture

- Flow: `main.cpp` → `Engine::init` (SDL window, GL 4.5 core context, GLEW) → `Level::createDoom3Room()` → `Renderer::loadScene()` → `Engine::run()` loop.
- The scene is not a triangle mesh. A `Level` is a list of planar quads (`Surface`: origin + `edge1`/`edge2` + normal); the compute shader intersects those planes directly. Add geometry via `Level::addPlane` / `addBox` / `addRoom` in `src/Scene.cpp`.
- Geometry and lights are uploaded as SSBOs using `GPUPlane` / `GPULight` (`src/Renderer.h`). Their memory layout must match the `Plane` / `Light` structs in `g_computeSrc` under std430 — update both together and preserve vec4 alignment.
- Material IDs are hardcoded indices into the 5-layer texture array, in upload order: `0` concrete, `1` metal floor, `2` ceiling, `3` pillar metal, `4` accent. Adding a material requires a new `TextureGenerator` function and a new slot in `Renderer::generateTextures`; keep it in sync with `Scene.cpp`.
- Collision is independent of rendering: `Player::collideAndSlide` uses `Level::floorY` / `ceilingY` / `boundsMinX...` for the room shell and treats only surfaces with material ID `3` or `4` as solid obstacles. New blocking geometry must use those IDs (or the collision code must change).
- Per-frame constants live in `Renderer::render` (ambient color/intensity, flashlight color/intensity, cone). Light intensity travels in `GPULight.col.w` and is applied as attenuation in the shader.

## Gotchas

- The context requests OpenGL 4.5 core and shaders are `#version 450 core`. The README's "4.3+" is misleading; 450 shaders need 4.5.
- The window title is "DOOM 3 Raytraced", unrelated to the repo name — this is expected.
- On resize, `Engine` updates the viewport and `Renderer::resize` recreates the output texture; keep those paths together.
