/*
 * ProceduralRT - Self-contained C++/OpenGL raytraced FPS engine
 *
 * Build instructions:
 *   mkdir build && cd build && cmake .. && make -j$(nproc)
 *
 * Prerequisites (Ubuntu/Debian):
 *   sudo apt install build-essential cmake libsdl2-dev libglew-dev libglm-dev
 *
 * Controls:
 *   WASD         - Movement
 *   Mouse        - Look around
 *   Space        - Jump
 *   F            - Toggle flashlight
 *   Escape       - Release/capture mouse cursor
 *   Alt+F4/Close - Quit
 */

#include "Engine.h"
#include <cstdio>

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    Engine engine;
    if (!engine.init(1280, 720)) {
        fprintf(stderr, "Engine initialization failed\n");
        return 1;
    }

    printf("ProceduralRT started.\n");
    printf("Controls: WASD=move, Mouse=look, Space=jump, F=flashlight, Esc=cursor\n");

    engine.run();

    printf("Shutting down.\n");
    return 0;
}
