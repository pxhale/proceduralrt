# ProceduralRT

A small raytraced FPS demo written in C++17 and OpenGL. It renders a DOOM 3-style
room entirely on the GPU with a compute shader — no meshes, no textures on disk,
no engine of any kind. Just a handful of source files and a lot of procedural
noise.

The idea is simple: describe the scene as a list of planes and lights, upload
them to the GPU, and let the shader do the ray tracing. Textures are generated at
startup, so the repo stays small and self-contained.

## Preview

![ProceduralRT running in the DOOM 3-style room](preview.gif)

![ProceduralRT screenshot](screenshot.png)

## What you need

- A GPU/driver that supports **OpenGL 4.5** (the shaders are `#version 450`)
- CMake 3.16 or newer and a C++17 compiler
- SDL2, GLEW, and GLM

On Ubuntu/Debian:

```sh
sudo apt install build-essential cmake libsdl2-dev libglew-dev libglm-dev
```

## Build and run

The easy way:

```sh
./run.sh
```

Or if you'd rather do it yourself:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
./build/ProceduralRT
```

It needs a real display and GPU. there's no headless mode.

## Controls

| Key | Action |
| --- | --- |
| `WASD` | Move |
| Mouse | Look around |
| `Space` | Jump |
| `F` | Toggle flashlight |
| `Esc` | Release/capture the mouse cursor |

## A quick tour

- `src/main.cpp` — entry point.
- `src/Engine.cpp` — window, input, and the main loop.
- `src/Renderer.cpp` — the compute shader (embedded as a string), scene uploads,
  and the final blit.
- `src/Scene.cpp` — the room, pillars, crates, and lights.
- `src/Player.cpp` — movement and collision.
- `src/PerlinNoise.cpp` — generates the procedural PBR textures.

Want to change the level? Add a few `addPlane` / `addBox` / `addRoom` calls in
`src/Scene.cpp`. Materials are indices into the texture array, so keep them in
sync with `Renderer::generateTextures` if you add a new one.

A note on the window title: it says "DOOM 3 Raytraced", which is a leftover from
the demo's inspiration and has nothing to do with the repo name.

## Roadmap

The longer-term goal is to grow this from a single-room demo into a small 3D
game engine. Rough list, no dates attached:

- **Level Editor** — a Hammer-inspired editor for building rooms and placing lights
- **Custom map format** — `.rtmap`, so scenes aren't hardcoded anymore
- **Lighting improvements** — better falloff, shadows, more light types
- **Better textures** — richer procedural materials, maybe some authored ones

## License

MIT — see [LICENSE](LICENSE).
