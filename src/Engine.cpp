#include "Engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"

namespace {

bool fileExists(const char* path) {
    std::error_code ec;
    return std::filesystem::is_regular_file(path, ec);
}

void applyDarkStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    style.WindowRounding = 4.0f;
    style.ChildRounding = 3.0f;
    style.FrameRounding = 3.0f;
    style.PopupRounding = 4.0f;
    style.ScrollbarRounding = 3.0f;
    style.GrabRounding = 3.0f;
    style.TabRounding = 3.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.WindowPadding = ImVec2(8.0f, 6.0f);
    style.FramePadding = ImVec2(7.0f, 3.0f);
    style.ItemSpacing = ImVec2(7.0f, 5.0f);

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = ImVec4(0.92f, 0.93f, 0.96f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.53f, 0.56f, 0.63f, 1.00f);
    c[ImGuiCol_WindowBg] = ImVec4(0.045f, 0.052f, 0.068f, 0.96f);
    c[ImGuiCol_ChildBg] = ImVec4(0.035f, 0.040f, 0.052f, 0.92f);
    c[ImGuiCol_PopupBg] = ImVec4(0.050f, 0.058f, 0.075f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(0.20f, 0.23f, 0.29f, 0.65f);
    c[ImGuiCol_FrameBg] = ImVec4(0.10f, 0.11f, 0.14f, 1.00f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.18f, 0.16f, 0.10f, 1.00f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.26f, 0.20f, 0.08f, 1.00f);
    c[ImGuiCol_TitleBg] = ImVec4(0.035f, 0.040f, 0.052f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.10f, 0.09f, 0.06f, 1.00f);
    c[ImGuiCol_MenuBarBg] = ImVec4(0.060f, 0.065f, 0.080f, 1.00f);
    c[ImGuiCol_Header] = ImVec4(0.20f, 0.16f, 0.07f, 0.85f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.32f, 0.25f, 0.09f, 0.90f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.40f, 0.31f, 0.10f, 1.00f);
    c[ImGuiCol_Button] = ImVec4(0.14f, 0.15f, 0.19f, 1.00f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.34f, 0.27f, 0.11f, 1.00f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.46f, 0.35f, 0.12f, 1.00f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.78f, 0.58f, 0.14f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.95f, 0.72f, 0.20f, 1.00f);
    c[ImGuiCol_CheckMark] = ImVec4(0.95f, 0.72f, 0.20f, 1.00f);
    c[ImGuiCol_Separator] = ImVec4(0.20f, 0.23f, 0.29f, 0.65f);
    c[ImGuiCol_Tab] = ImVec4(0.10f, 0.11f, 0.14f, 1.00f);
    c[ImGuiCol_TabHovered] = ImVec4(0.34f, 0.27f, 0.11f, 1.00f);
    c[ImGuiCol_TabSelected] = ImVec4(0.28f, 0.22f, 0.09f, 1.00f);
}

} // namespace

bool Engine::init(int width, int height, const char* mapPath, bool startInEditor) {
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        return false;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    m_window = SDL_CreateWindow("ProceduralRT",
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
    SDL_GL_SetSwapInterval(1);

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

    // Dear ImGui setup.
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.IniFilename = nullptr;
    io.FontGlobalScale = 1.0f;
    static const char* kFontCandidates[] = {
        "/usr/share/fonts/TTF/JetBrainsMono-Regular.ttf",
        "/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-Regular.ttf",
        "/usr/share/fonts/Adwaita/AdwaitaSans-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
    };
    for (const char* font : kFontCandidates) {
        if (fileExists(font)) {
            io.Fonts->AddFontFromFileTTF(font, 15.0f);
            break;
        }
    }
    applyDarkStyle();

    if (!ImGui_ImplSDL2_InitForOpenGL(m_window, m_glContext)) {
        fprintf(stderr, "ImGui SDL2 backend init failed\n");
        return false;
    }
    if (!ImGui_ImplOpenGL3_Init("#version 450")) {
        fprintf(stderr, "ImGui OpenGL3 backend init failed\n");
        return false;
    }
    m_imguiReady = true;

    if (!m_renderer.init(width, height)) {
        fprintf(stderr, "Renderer init failed\n");
        return false;
    }
    if (!m_editor.init()) {
        fprintf(stderr, "Editor init failed\n");
        return false;
    }

    // Map: explicit CLI path first, otherwise the built-in demo document.
    m_map = MapFile::createDefaultMap();
    m_mapPath = "maps/doom3_room.rtmap";
    if (mapPath) {
        MapData loaded;
        if (MapFile::load(mapPath, loaded)) {
            m_map = loaded;
            m_mapPath = mapPath;
            printf("Loaded map: %s\n", mapPath);
        } else {
            fprintf(stderr, "Failed to load '%s', using built-in level\n", mapPath);
        }
    }

    applyMap();
    m_player.spawn(m_level.playerSpawn, m_level.playerYaw);
    m_editor.setMap(m_map, m_mapPath);

    if (startInEditor) {
        setMode(Mode::Edit);
    } else {
        setMode(Mode::Play);
    }

    updateTitle();
    return true;
}

void Engine::applyMap() {
    m_level = MapFile::compileLevel(m_map);
    m_renderer.loadScene(m_level);
}

void Engine::setMode(Mode mode) {
    if (mode == m_mode && m_mode == Mode::Edit) {
        m_editor.setActive(true);
        return;
    }

    if (mode == Mode::Edit) {
        m_mode = Mode::Edit;
        m_map = m_editor.map();
        applyMap();
        m_editor.enter(m_player.eyePosition(), m_player.yaw(), m_player.pitch());
        m_editor.setActive(true);
        m_editor.setMouseLook(false);
        m_editorMouseLook = false;
        if (SDL_GetRelativeMouseMode() == SDL_TRUE) {
            SDL_SetRelativeMouseMode(SDL_FALSE);
        }
        m_mouseCaptured = false;
        printf("Mode: EDITOR\n");
    } else {
        m_mode = Mode::Play;
        m_editor.setActive(false);
        m_editor.setMouseLook(false);
        m_editorMouseLook = false;
        m_map = m_editor.map();
        m_mapPath = m_editor.mapPath();
        applyMap();
        m_player.spawn(m_level.playerSpawn, m_level.playerYaw);
        SDL_SetRelativeMouseMode(SDL_TRUE);
        m_mouseCaptured = true;
        printf("Mode: PLAY\n");
    }
}

void Engine::shutdown() {
    m_editor.shutdown();
    m_renderer.shutdown();
    if (m_imguiReady) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
        m_imguiReady = false;
    }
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
            bool ctrl = (ev.key.keysym.mod & KMOD_CTRL) != 0;
            bool alt = (ev.key.keysym.mod & KMOD_ALT) != 0;

            bool typing = ImGui::GetIO().WantTextInput;
            if (!ev.key.repeat && !typing && !ctrl && !alt &&
                ev.key.keysym.scancode == SDL_SCANCODE_TAB) {
                setMode(m_mode == Mode::Edit ? Mode::Play : Mode::Edit);
                break;
            }
            if (!ev.key.repeat && !ctrl && !alt &&
                ev.key.keysym.scancode == SDL_SCANCODE_F5) {
                setMode(m_mode == Mode::Edit ? Mode::Play : Mode::Edit);
                break;
            }

            if (ev.key.keysym.scancode == SDL_SCANCODE_F3) {
                m_showDebug = !m_showDebug;
            }
            if (m_mode == Mode::Edit) {
                m_editor.handleKey(ev.key);
            } else {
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
            }
            break;
        }

        case SDL_KEYUP:
            m_keys[ev.key.keysym.scancode] = 0;
            break;

        case SDL_MOUSEMOTION:
            if (m_mode == Mode::Edit) {
                if (m_editorMouseLook) {
                    m_editor.addMouseMotion(static_cast<float>(ev.motion.xrel),
                                            static_cast<float>(ev.motion.yrel));
                }
            } else if (m_mouseCaptured) {
                m_player.addMouseMotion(static_cast<float>(ev.motion.xrel),
                                        static_cast<float>(ev.motion.yrel));
            }
            break;

        case SDL_MOUSEBUTTONDOWN:
            if (m_mode == Mode::Edit) {
                if (ev.button.button == SDL_BUTTON_RIGHT &&
                    !m_editorMouseLook &&
                    !ImGui::GetIO().WantCaptureMouse &&
                    m_editor.over3D()) {
                    SDL_SetRelativeMouseMode(SDL_TRUE);
                    m_mouseCaptured = true;
                    m_editorMouseLook = true;
                    m_editor.setMouseLook(true);
                }
            } else if (!m_mouseCaptured) {
                SDL_SetRelativeMouseMode(SDL_TRUE);
                m_mouseCaptured = true;
            }
            break;

        case SDL_MOUSEBUTTONUP:
            if (m_mode == Mode::Edit && m_editorMouseLook &&
                ev.button.button == SDL_BUTTON_RIGHT) {
                m_editorMouseLook = false;
                m_editor.setMouseLook(false);
                SDL_SetRelativeMouseMode(SDL_FALSE);
                m_mouseCaptured = false;
            }
            break;

        case SDL_WINDOWEVENT:
            if (ev.window.event == SDL_WINDOWEVENT_RESIZED) {
                int w = ev.window.data1;
                int h = ev.window.data2;
                if (h == 0) h = 1;
                glViewport(0, 0, w, h);
                m_renderer.resize(w, h);
            } else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                std::memset(m_keys, 0, sizeof(m_keys));
                if (m_editorMouseLook) {
                    m_editorMouseLook = false;
                    m_editor.setMouseLook(false);
                    SDL_SetRelativeMouseMode(SDL_FALSE);
                    m_mouseCaptured = false;
                }
            }
            break;
    }
}

void Engine::update(float dt) {
    if (m_mode == Mode::Edit) {
        m_editor.update(dt, m_keys, m_editorMouseLook);

        m_mapPath = m_editor.mapPath();
        if (m_editor.consumeMapDirty()) {
            m_map = m_editor.map();
            applyMap();
        }
        if (m_editor.consumePlayRequest()) {
            setMode(Mode::Play);
        }
        if (m_editor.consumeExitRequest()) {
            m_running = false;
        }
    } else {
        m_player.update(dt, m_level, m_keys);
    }
}

void Engine::drawHud() {
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    ImU32 col = IM_COL32(230, 230, 235, 190);
    dl->AddLine(ImVec2(center.x - 7, center.y), ImVec2(center.x + 7, center.y), col, 1.5f);
    dl->AddLine(ImVec2(center.x, center.y - 7), ImVec2(center.x, center.y + 7), col, 1.5f);

    dl->AddText(ImVec2(14, 12), IM_COL32(230, 230, 235, 210),
                "WASD move   Space jump   F flashlight   Tab editor   Esc cursor   F3 debug");
    if (m_player.flashlightOn()) {
        dl->AddText(ImVec2(14, 32), IM_COL32(255, 210, 120, 220), "FLASHLIGHT ON");
    }
    if (m_showDebug) {
        char telemetry[192];
        glm::vec3 p = m_player.position();
        std::snprintf(telemetry, sizeof(telemetry),
                      "pos %.2f %.2f %.2f   %s   %d planes   %d lights",
                      p.x, p.y, p.z, m_player.onGround() ? "grounded" : "airborne",
                      static_cast<int>(m_level.surfaces.size()),
                      static_cast<int>(m_level.lights.size()));
        dl->AddText(ImVec2(io.DisplaySize.x - 430.0f, 12.0f),
                    IM_COL32(190, 200, 215, 200), telemetry);
    }
    if (!m_mouseCaptured) {
        dl->AddText(ImVec2(14, io.DisplaySize.y - 28),
                    IM_COL32(255, 210, 120, 230),
                    "Mouse released - click to capture, Tab to edit");
    }
}

void Engine::renderFrame() {
    int w, h;
    SDL_GetWindowSize(m_window, &w, &h);
    if (h == 0) h = 1;
    float aspect = static_cast<float>(w) / static_cast<float>(h);

    glm::vec3 camPos;
    glm::vec3 camFwd;
    glm::vec3 camRight;
    glm::vec3 camUp;
    bool flashOn = false;
    glm::vec3 flashPos;
    glm::vec3 flashDir;

    if (m_mode == Mode::Edit) {
        camPos = m_editor.cameraPos();
        camFwd = m_editor.cameraFwd();
        camRight = m_editor.cameraRight();
        camUp = m_editor.cameraUp();
    } else {
        camPos = m_player.eyePosition();
        camFwd = m_player.forward();
        camRight = m_player.right();
        camUp = glm::normalize(glm::cross(camFwd, camRight));
        flashOn = m_player.flashlightOn();
        flashPos = camPos + camFwd * 0.3f;
        flashDir = camFwd;
    }

    float fovTan = std::tan(glm::radians(Lighting::kFovDeg * 0.5f));
    float time = static_cast<float>(SDL_GetTicks64()) / 1000.0f;

    m_renderer.render(camPos, camFwd, camRight, camUp, fovTan, aspect,
                      flashOn, flashPos, flashDir,
                      Lighting::kDefaultFlashlightConeDeg, time);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    if (m_mode == Mode::Edit) {
        m_editor.drawUI(w, h, m_editorMouseLook);
        m_editor.drawOverlay(camPos, camFwd, camRight, camUp, fovTan, aspect,
                             m_renderer.depthTexture(), w, h);
    } else {
        drawHud();
    }

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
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
            if (m_imguiReady) ImGui_ImplSDL2_ProcessEvent(&ev);
            handleEvent(ev, m_running);
            if (!m_running) break;
        }
        if (!m_running) break;

        update(dt);
        renderFrame();
        SDL_GL_SwapWindow(m_window);

        m_frameIndex++;
        if (m_frameLimit >= 0 && m_frameIndex >= m_frameLimit) {
            m_running = false;
        }

        m_frameCount++;
        m_fpsTimer += dt;
        if (m_fpsTimer >= 0.5f) {
            m_lastFps = static_cast<int>(m_frameCount / std::max(m_fpsTimer, 1e-4f));
            m_frameCount = 0;
            m_fpsTimer = 0.0f;
            updateTitle();
        }
    }
}

void Engine::updateTitle() {
    char title[320];
    const char* mode = m_mode == Mode::Edit ? "EDITOR" : "PLAY";
    std::snprintf(title, sizeof(title), "ProceduralRT - %s [%s]%s - %d FPS",
                  std::filesystem::path(m_mapPath).filename().string().c_str(),
                  mode, m_editor.modified() ? " *" : "", m_lastFps);
    SDL_SetWindowTitle(m_window, title);
}
