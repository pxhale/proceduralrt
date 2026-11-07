#pragma once

#include <GL/glew.h>
#include <SDL2/SDL.h>
#include "imgui.h"
#include <glm/glm.hpp>
#include <array>
#include <string>
#include <vector>
#include "MapFile.h"
#include "TextureGen.h"

// Hammer-inspired in-engine level editor.
//
// The editor combines a free-fly 3D view (the ray-traced scene behind the UI)
// with three orthographic construction views (top / front / side), a world
// outliner, an inspector and a procedural material palette. All document
// changes are snapshotted for undo/redo and recompiled into the renderer.
class Editor {
public:
    Editor() = default;
    ~Editor();

    bool init();
    void shutdown();

    bool active() const { return m_active; }
    void setActive(bool active);
    void enter(const glm::vec3& pos, float yaw, float pitch);

    void setMap(const MapData& map, const std::string& path);
    const MapData& map() const { return m_map; }
    const std::string& mapPath() const { return m_mapPath; }
    bool modified() const { return m_modified; }

    // Camera pose used by the engine while the editor is active.
    glm::vec3 cameraPos() const { return m_camera.pos; }
    glm::vec3 cameraFwd() const;
    glm::vec3 cameraRight() const;
    glm::vec3 cameraUp() const;

    // Engine input hooks.
    void addMouseMotion(float dx, float dy);
    void handleKey(const SDL_KeyboardEvent& key);
    void update(float dt, const uint8_t* keys, bool mouseLook);
    void setMouseLook(bool looking) { m_mouseLook = looking; }
    bool mouseLook() const { return m_mouseLook; }

    // Builds the ImGui windows. Call between ImGui::NewFrame() and
    // ImGui::Render(). `screenW/H` are framebuffer pixels.
    void drawUI(int screenW, int screenH, bool mouseLook);

    // Draws the 3D construction overlay. Call after the scene render and
    // before ImGui_ImplOpenGL3_RenderDrawData(). `depthTex` may be 0.
    void drawOverlay(const glm::vec3& camPos, const glm::vec3& camFwd,
                     const glm::vec3& camRight, const glm::vec3& camUp,
                     float fovTan, float aspect, GLuint depthTex,
                     int screenW, int screenH);

    bool over3D() const { return m_over3D; }
    bool consumeMapDirty();
    bool consumePlayRequest();
    bool consumeExitRequest();
    bool consumeReloadRequest();

    void setStatus(const char* fmt, ...);

private:
    struct CameraState {
        glm::vec3 pos{0.0f, 1.6f, -6.0f};
        float yaw = 0.0f;
        float pitch = 0.0f;
    };

    struct OrthoView {
        glm::vec2 center{0.0f};
        float scale = 28.0f;
        ImVec2 canvasSize{400.0f, 200.0f};
        bool initialized = false;
    };

    struct Snapshot {
        MapData map;
        std::vector<int> brushes;
        int light = -1;
    };

    struct LineVertex {
        glm::vec3 pos;
        glm::vec4 color;
    };

    enum class Tool { Select, CreateBrush, CreateLight };

    enum class DragMode {
        None,
        Pan,
        MoveBrush,
        ResizeBrush,
        CreateBrush,
    };

    enum class AxisView { Top = 0, Front = 1, Side = 2 };

    struct OrthoMapping {
        ImVec2 origin{0.0f, 0.0f};
        ImVec2 size{1.0f, 1.0f};
        glm::vec2 center{0.0f};
        float scale = 28.0f;
        AxisView view = AxisView::Top;
        glm::vec2 toScreen(const glm::vec2& world) const;
        glm::vec2 toWorld(const ImVec2& screen) const;
    };

    // --- UI ---
    void drawMenuBar();
    void drawToolbar(float y, float width);
    void drawOutliner(float x, float y, float w, float h);
    void drawInspector(float x, float y, float w, float h);
    void drawOrthoWindow(float x, float y, float w, float h);
    void drawOrthoPane(AxisView view, const char* title, const ImVec2& size);
    void drawStatusBar(float y, float width);
    void drawModals();
    void drawMaterialPalette();

    // --- Ortho interaction helpers ---
    OrthoMapping makeMapping(AxisView view, const ImVec2& origin,
                             const ImVec2& size) const;
    void fitView(AxisView view);
    void fitAllViews();
    void drawOrthoContents(const OrthoMapping& map, ImDrawList* drawList,
                           bool hovered);
    void handleOrthoInput(const OrthoMapping& map, bool hovered);
    void beginOrthoDrag(const OrthoMapping& map, const glm::vec2& world);
    void updateOrthoDrag(const OrthoMapping& map, const glm::vec2& world);
    void endOrthoDrag(const OrthoMapping& map);
    void cancelOrthoDrag();

    // --- 3D interaction ---
    void handle3DInput();
    void pick3D(int mouseX, int mouseY);
    void placeLight3D(int mouseX, int mouseY);

    // --- Document operations ---
    void newDocument(bool empty);
    void loadDocument(const std::string& path);
    void saveDocument(const std::string& path);
    void reloadDocument();
    void pushUndo();
    void undo();
    void redo();
    void deleteSelection();
    void duplicateSelection();
    void selectAll();
    void clearSelection();
    void nudgeSelection(const glm::vec3& delta);
    void setSpawnToCamera();
    void markDirty();
    void sanitizeSelection();
    Brush& primaryBrush();
    const Brush& primaryBrush() const;
    glm::vec3 selectionCenter() const;
    glm::vec3 selectionSize() const;
    void selectBrush(int index, bool additive);
    void selectLight(int index, bool additive);

    // --- Helpers ---
    float snapValue() const;
    static float snapFloat(float v, float snap);
    glm::vec3 snapVec(const glm::vec3& v) const;
    static glm::vec2 projectOrtho(const glm::vec3& p, AxisView view);
    static glm::vec3 absorbOrtho(const glm::vec2& p, const glm::vec3& reference,
                                 AxisView view);
    static glm::vec4 materialColor(int mat);
    static const char* materialName(int mat);
    void buildMaterialPreviews();
    void updatePreviewTexture(int mat);
    void appendLines(std::vector<LineVertex>& out);
    void drawLineBatch(const std::vector<LineVertex>& lines,
                       const glm::mat4& viewProj, const glm::vec3& camPos,
                       GLuint depthTex, int screenW, int screenH);
    void addLine(std::vector<LineVertex>& out, const glm::vec3& a,
                 const glm::vec3& b, const glm::vec4& color);
    void addBoxLines(std::vector<LineVertex>& out, const glm::vec3& mn,
                     const glm::vec3& mx, const glm::vec4& color);
    void addCrossLines(std::vector<LineVertex>& out, const glm::vec3& p,
                       float size, const glm::vec4& color);
    bool rayBrush(const glm::vec3& ro, const glm::vec3& rd, const Brush& b,
                  float* t) const;
    bool rayRoom(const glm::vec3& ro, const glm::vec3& rd, float* t) const;

    // --- State ---
    MapData m_map;
    std::string m_mapPath = "maps/untitled.rtmap";
    bool m_active = false;
    bool m_initialized = false;
    bool m_modified = false;
    bool m_mapDirty = false;

    std::vector<int> m_selectedBrushes;
    int m_selectedLight = -1;

    std::vector<Snapshot> m_undoStack;
    std::vector<Snapshot> m_redoStack;

    CameraState m_camera;
    float m_flySpeed = 9.0f;
    bool m_mouseLook = false;
    bool m_over3D = false;

    OrthoView m_views[3];
    Tool m_tool = Tool::Select;
    int m_snapIndex = 1;
    float m_newBrushHeight = 3.0f;
    int m_newBrushMaterial = 0;
    int m_faceSelection = -1;  // -1 = all faces, 0..5 = one face

    DragMode m_dragMode = DragMode::None;
    AxisView m_dragView = AxisView::Top;
    int m_dragCorner = -1;
    glm::vec2 m_dragStartWorld{0.0f};
    std::vector<Brush> m_dragStartBrushes;
    int m_dragPrimary = -1;
    bool m_dragUndoPushed = false;
    glm::vec2 m_createStart{0.0f};
    glm::vec2 m_createCurrent{0.0f};
    glm::vec2 m_panStart{0.0f};
    glm::vec2 m_panCenter{0.0f};

    int m_lastScreenW = 1280;
    int m_lastScreenH = 720;
    float m_lastMenuHeight = 24.0f;
    float m_lastToolbarHeight = 38.0f;
    float m_statusTimer = 0.0f;
    std::string m_status;
    bool m_showGrid = true;
    bool m_showBrushBounds = true;
    bool m_showLights = true;

    bool m_showOpenDialog = false;
    bool m_showSaveAsDialog = false;
    bool m_showAbout = false;
    char m_pathBuffer[512] = {};
    std::vector<std::string> m_mapFiles;
    int m_selectedFile = -1;
    bool m_scanMaps = false;

    bool m_playRequest = false;
    bool m_exitRequest = false;
    bool m_reloadRequest = false;

    // GL preview textures for the material palette.
    std::array<GLuint, kNumMaterials> m_materialPreviews{};
    GLuint m_lineProgram = 0;
    GLuint m_lineVao = 0;
    GLuint m_lineVbo = 0;
    GLint m_lineViewProj = -1;
    GLint m_lineCamPos = -1;
    GLint m_lineDepth = -1;
    GLint m_lineResolution = -1;
    GLint m_lineUseDepth = -1;
    std::vector<LineVertex> m_lineScratch;
};
