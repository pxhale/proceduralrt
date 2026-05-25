#include "Engine.h"
#include <cstdio>
#include <cmath>

bool Engine::init(int width, int height) {
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        return false;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    m_window = SDL_CreateWindow("DOOM 3 Raytraced",
                                SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                width, height,
                                SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!m_window) {
        fprintf(stderr, "Window creation failed: %s\n", SDL_GetError());
        return false;
    }

    m_glContext = SDL_GL_CreateContext(m_window);
    if (!m_glContext) {
        fprintf(stderr, "GL context creation failed: %s\n", SDL_GetError());
        return false;
    }

    glewExperimental = GL_TRUE;
    GLenum glewErr = glewInit();
    if (glewErr != GLEW_OK) {
        fprintf(stderr, "GLEW init failed: %s\n", glewGetErrorString(glewErr));
        return false;
    }

    glViewport(0, 0, width, height);

    printf("OpenGL %s, GLSL %s\n",
           glGetString(GL_VERSION),
           glGetString(GL_SHADING_LANGUAGE_VERSION));

    SDL_SetRelativeMouseMode(SDL_TRUE);

    if (!m_renderer.init(width, height)) {
        fprintf(stderr, "Renderer init failed\n");
        return false;
    }

    m_level = Level::createDoom3Room();
    m_renderer.loadScene(m_level);
    m_player.spawn(m_level.playerSpawn, m_level.playerYaw);

    return true;
}

void Engine::shutdown() {
    if (m_glContext) {
        SDL_GL_DeleteContext(m_glContext);
        m_glContext = nullptr;
    }
    if (m_window) {
        SDL_DestroyWindow(m_window);
        m_window = nullptr;
    }
    SDL_Quit();
}

Engine::~Engine() {
    shutdown();
}

void Engine::handleEvent(const SDL_Event& ev, bool& running) {
    switch (ev.type) {
        case SDL_QUIT:
            running = false;
            break;

        case SDL_KEYDOWN: {
            m_keys[ev.key.keysym.scancode] = 1;
            if (ev.key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
                if (m_mouseCaptured) {
                    SDL_SetRelativeMouseMode(SDL_FALSE);
                    m_mouseCaptured = false;
                } else {
                    SDL_SetRelativeMouseMode(SDL_TRUE);
                    m_mouseCaptured = true;
                }
            }
            if (ev.key.keysym.scancode == SDL_SCANCODE_F) {
                m_player.toggleFlashlight();
            }
            break;
        }

        case SDL_KEYUP:
            m_keys[ev.key.keysym.scancode] = 0;
            break;

        case SDL_MOUSEMOTION:
            if (m_mouseCaptured) {
                m_player.addMouseMotion(
                    static_cast<float>(ev.motion.xrel),
                    static_cast<float>(ev.motion.yrel)
                );
            }
            break;

        case SDL_MOUSEBUTTONDOWN:
            if (!m_mouseCaptured) {
                SDL_SetRelativeMouseMode(SDL_TRUE);
                m_mouseCaptured = true;
            }
            break;

        case SDL_WINDOWEVENT:
            if (ev.window.event == SDL_WINDOWEVENT_RESIZED) {
                int w = ev.window.data1;
                int h = ev.window.data2;
                if (h == 0) h = 1;
                glViewport(0, 0, w, h);
                m_renderer.resize(w, h);
            }
            break;
    }
}

void Engine::update(float dt) {
    m_player.update(dt, m_level, m_keys);

    float fovDeg = 85.0f;
    float fovTan = std::tan(glm::radians(fovDeg * 0.5f));

    int w, h;
    SDL_GetWindowSize(m_window, &w, &h);
    float aspect = static_cast<float>(w) / static_cast<float>(h);

    glm::vec3 camPos = m_player.eyePosition();
    glm::vec3 camFwd = m_player.forward();
    glm::vec3 camRight = m_player.right();
    glm::vec3 camUp = glm::normalize(glm::cross(camFwd, camRight));

    glm::vec3 flashPos = camPos + camFwd * 0.3f;
    glm::vec3 flashDir = camFwd;

    float time = static_cast<float>(SDL_GetTicks()) / 1000.0f;

    m_renderer.render(camPos, camFwd, camRight, camUp,
                      fovTan, aspect,
                      m_player.flashlightOn(), flashPos, flashDir, 55.0f, time);

    SDL_GL_SwapWindow(m_window);

    m_frameCount++;
    m_fpsTimer += dt;
    if (m_fpsTimer >= 0.5f) {
        m_lastFps = static_cast<int>(m_frameCount / m_fpsTimer);
        m_frameCount = 0;
        m_fpsTimer = 0.0f;
        char title[64];
        std::snprintf(title, sizeof(title), "DOOM 3 Raytraced - %d FPS", m_lastFps);
        SDL_SetWindowTitle(m_window, title);
    }
}

void Engine::run() {
    m_running = true;
    uint32_t lastTicks = SDL_GetTicks();

    while (m_running) {
        uint32_t now = SDL_GetTicks();
        float dt = static_cast<float>(now - lastTicks) / 1000.0f;
        lastTicks = now;

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            handleEvent(ev, m_running);
        }

        update(dt);
    }
}
