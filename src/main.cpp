/*
 * ProceduralRT - a small C++17 / OpenGL 4.5 ray-traced game engine and
 * Hammer-inspired level editor.
 *
 * Build:
 *   ./run.sh
 * or:
 *   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
 *   cmake --build build -j"$(nproc)"
 *
 * Prerequisites (Ubuntu/Debian):
 *   sudo apt install build-essential cmake libsdl2-dev libglew-dev libglm-dev
 *
 * Usage:
 *   ProceduralRT [options] [maps/name.rtmap]
 *
 * Options:
 *   -e, --editor   Start directly in the level editor
 *   --validate F   Load a map and compile it without opening a window
 *   --frames N     Quit after N frames (used for smoke tests)
 *   -h, --help     Show this help
 *
 * Play controls:
 *   WASD          - Movement
 *   Mouse         - Look around
 *   Space         - Jump
 *   F             - Toggle flashlight
 *   Tab / F5      - Toggle level editor
 *   Esc           - Release/capture mouse cursor
 *   F3            - Toggle debug telemetry
 *   Alt+F4/Close  - Quit
 *
 * Editor controls are listed in README.md and in Help -> Controls.
 */

#include "Engine.h"
#include "MapFile.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

int main(int argc, char* argv[]) {
    const char* mapPath = nullptr;
    bool startInEditor = false;
    int frameLimit = -1;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            printf("Usage: %s [options] [map.rtmap]\n", argv[0]);
            printf("  map.rtmap      - load a .rtmap file (built-in room when omitted)\n");
            printf("  -e, --editor   - start directly in the level editor\n");
            printf("  --validate F   - load/compile map F without opening a window\n");
            printf("  --frames N     - quit after N frames (smoke testing)\n");
            printf("  -h, --help     - show this help\n");
            printf("\nEditor: Tab toggles the in-game level editor; see README.md\n");
            return 0;
        }
        if (!strcmp(argv[i], "-e") || !strcmp(argv[i], "--editor")) {
            startInEditor = true;
            continue;
        }
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) {
            frameLimit = atoi(argv[++i]);
            continue;
        }
        if (!strcmp(argv[i], "--validate")) {
            const char* path = (i + 1 < argc) ? argv[i + 1] : nullptr;
            MapData map;
            if (path) {
                if (!MapFile::load(path, map)) {
                    fprintf(stderr, "Validation failed: %s\n", path);
                    return 1;
                }
            } else {
                map = MapFile::createDefaultMap();
            }
            Level level = MapFile::compileLevel(map);
            printf("valid: %s: %d brushes, %d quads, %d lights, "
                   "%d surfaces, %d solid boxes\n",
                   path ? path : "<built-in>",
                   static_cast<int>(map.brushes.size()),
                   static_cast<int>(map.quads.size()),
                   static_cast<int>(map.lights.size()),
                   static_cast<int>(level.surfaces.size()),
                   static_cast<int>(level.solids.size()));
            return 0;
        }
        mapPath = argv[i];
    }

    Engine engine;
    engine.setFrameLimit(frameLimit);
    if (!engine.init(1280, 720, mapPath, startInEditor)) {
        fprintf(stderr, "Engine initialization failed\n");
        return 1;
    }

    printf("ProceduralRT started.\n");
    printf("Controls: WASD=move, Mouse=look, Space=jump, F=flashlight, "
           "Tab=editor, F5=playtest, Esc=cursor, F3=debug\n");

    engine.run();

    printf("Shutting down.\n");
    return 0;
}
