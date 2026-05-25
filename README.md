# ProceduralRT

A self-contained OpenGL compute-shader raytraced FPS engine with procedurally generated PBR textures.

Renders a 3D scene entirely via a ray tracing compute shader — no rasterization. Features procedural PBR-style textures generated with Perlin noise, dynamic lighting, a flashlight, and first-person movement with collision.

## Features

- **Full ray tracing** through a GPU compute shader (GLSL)
- **Procedural PBR textures** — concrete, metal floor, ceiling tiles, pillar metal, and accent materials generated at startup via Perlin noise
- **Multiple colored lights** with falloff, plus a player flashlight
- **Collision detection** — swept sphere vs. axis-aligned bounding box
- **First-person controls** — WASD, mouse look, jump, flashlight toggle
- **Single-room level** with pillars and crates

## Dependencies

- C++17 compiler
- CMake ≥ 3.16
- SDL2
- GLEW
- OpenGL (4.3+ for compute shaders)
- GLM

### Ubuntu / Debian

```
sudo apt install build-essential cmake libsdl2-dev libglew-dev libglm-dev
```

### Arch Linux

```
sudo pacman -S base-devel cmake sdl2 glew glm
```

### macOS (Homebrew)

```
brew install cmake sdl2 glew glm
```

## Build & Run

```sh
./run.sh
```

Or manually:

```sh
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
./ProceduralRT
```

## Controls

| Key | Action |
|-----|--------|
| WASD | Move |
| Mouse | Look around |
| Space | Jump |
| F | Toggle flashlight |
| Escape | Release / capture mouse cursor |
| Alt+F4 / window close | Quit |

## Project Structure

```
src/
  main.cpp        — Entry point, engine init
  Engine.h/cpp    — Main loop, event handling, FPS counter
  Renderer.h/cpp  — Compute shader setup, scene upload, dispatch
  Scene.h/cpp     — Level geometry (planes, boxes, rooms)
  Player.h/cpp    — First-person controller, collision
  PerlinNoise.h/cpp — Perlin noise + procedural texture generation
CMakeLists.txt
run.sh
```

## License

MIT
