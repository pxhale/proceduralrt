#pragma once

#include "Renderer.h"
#include "Player.h"
#include "Scene.h"
#include <SDL2/SDL.h>

class Engine {
public:
    Engine() = default;
    ~Engine();

    bool init(int width, int height);
    void run();
    void shutdown();

private:
    void handleEvent(const SDL_Event& ev, bool& running);
    void update(float dt);

    SDL_Window* m_window = nullptr;
    SDL_GLContext m_glContext = nullptr;

    Renderer m_renderer;
    Player m_player;
    Level m_level;

    bool m_mouseCaptured = true;
    bool m_running = false;
    int m_frameCount = 0;
    float m_fpsTimer = 0.0f;
    int m_lastFps = 0;

    uint8_t m_keys[SDL_NUM_SCANCODES] = {0};
};
