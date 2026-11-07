#pragma once

#include "Renderer.h"
#include "Player.h"
#include "Scene.h"
#include "Editor.h"
#include "MapFile.h"
#include <SDL2/SDL.h>
#include <string>

class Engine {
public:
    Engine() = default;
    ~Engine();

    // mapPath: optional .rtmap file to load; built-in level when null.
    // startInEditor: open directly in editor mode.
    bool init(int width, int height, const char* mapPath = nullptr,
              bool startInEditor = false);
    void run();
    void shutdown();
    void setFrameLimit(int frames) { m_frameLimit = frames; }

private:
    enum class Mode { Play, Edit };

    void handleEvent(const SDL_Event& ev, bool& running);
    void update(float dt);
    void renderFrame();
    void drawHud();
    void applyMap();
    void setMode(Mode mode);
    void updateTitle();

    SDL_Window* m_window = nullptr;
    SDL_GLContext m_glContext = nullptr;

    Renderer m_renderer;
    Player m_player;
    Level m_level;
    MapData m_map;
    Editor m_editor;

    Mode m_mode = Mode::Play;
    std::string m_mapPath = "maps/doom3_room.rtmap";
    bool m_mouseCaptured = true;
    bool m_editorMouseLook = false;
    bool m_showDebug = false;
    bool m_imguiReady = false;
    bool m_running = false;
    int m_frameLimit = -1;
    int m_frameIndex = 0;

    int m_frameCount = 0;
    float m_fpsTimer = 0.0f;
    int m_lastFps = 0;

    uint8_t m_keys[SDL_NUM_SCANCODES] = {0};
};
