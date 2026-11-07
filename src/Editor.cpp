#include "Editor.h"
#include "TextureGen.h"
#include "Lighting.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <functional>
#include <system_error>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace {

ImU32 colorU32(const glm::vec4& c) {
    return ImGui::GetColorU32(ImVec4(c.r, c.g, c.b, c.a));
}

const char* kMaterialNames[kNumMaterials] = {
    "Concrete", "Metal Floor", "Ceiling Tile", "Brushed Metal",
    "Painted Metal", "Rusted Metal", "Brick", "Wood Planks",
    "Hazard Stripe", "Steel Panel", "Light Panel",
};

const ImVec4 kMaterialSwatches[kNumMaterials] = {
    ImVec4(0.52f, 0.52f, 0.50f, 1.0f),
    ImVec4(0.39f, 0.43f, 0.48f, 1.0f),
    ImVec4(0.25f, 0.27f, 0.31f, 1.0f),
    ImVec4(0.57f, 0.62f, 0.68f, 1.0f),
    ImVec4(0.55f, 0.28f, 0.22f, 1.0f),
    ImVec4(0.46f, 0.27f, 0.16f, 1.0f),
    ImVec4(0.48f, 0.24f, 0.18f, 1.0f),
    ImVec4(0.52f, 0.38f, 0.22f, 1.0f),
    ImVec4(0.62f, 0.52f, 0.12f, 1.0f),
    ImVec4(0.35f, 0.38f, 0.42f, 1.0f),
    ImVec4(0.86f, 0.90f, 1.00f, 1.0f),
};

const char* kFaceNames[6] = {"+X", "-X", "+Y (top)", "-Y (bottom)", "+Z", "-Z"};
const float kSnapLevels[6] = {0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f};
const char* kSnapNames[6] = {"0.125", "0.25", "0.5", "1", "2", "4"};
const float kMinBrushSize = 0.05f;
const float kEditorFovDeg = Lighting::kFovDeg;

const glm::vec4 kGridMinor(0.23f, 0.25f, 0.31f, 0.55f);
const glm::vec4 kGridMajor(0.36f, 0.39f, 0.48f, 0.75f);
const glm::vec4 kRoomLine(0.52f, 0.58f, 0.72f, 0.65f);
const glm::vec4 kSelection(1.0f, 0.78f, 0.12f, 1.0f);
const glm::vec4 kSelectionSoft(1.0f, 0.78f, 0.12f, 0.20f);
const glm::vec4 kSpawnColor(0.25f, 1.0f, 0.40f, 1.0f);

const char* g_lineVs = R"glsl(
#version 450 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
uniform mat4 uViewProj;
uniform vec3 uCamPos;
out vec4 vColor;
out float vDist;
void main() {
    gl_Position = uViewProj * vec4(aPos, 1.0);
    vColor = aColor;
    vDist = length(aPos - uCamPos);
}
)glsl";

const char* g_lineFs = R"glsl(
#version 450 core
in vec4 vColor;
in float vDist;
out vec4 fragColor;
uniform sampler2D uDepth;
uniform vec2 uResolution;
uniform bool uUseDepth;
void main() {
    if (uUseDepth) {
        ivec2 p = ivec2(gl_FragCoord.xy);
        float d = texelFetch(uDepth, p, 0).r;
        if (vDist > d + 0.06) discard;
    }
    fragColor = vColor;
}
)glsl";

GLuint compileEditorShader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        char log[1024];
        GLsizei len;
        glGetShaderInfoLog(shader, sizeof(log), &len, log);
        fprintf(stderr, "Editor shader compile error: %.*s\n", len, log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

void ensureParentDirs(const std::string& path) {
    std::filesystem::path p(path);
    if (p.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
    }
}

std::vector<uint8_t> generatePreviewData(int material, int size) {
    switch (material) {
        case 0: return TextureGenerator::generateConcrete(size);
        case 1: return TextureGenerator::generateMetalFloor(size);
        case 2: return TextureGenerator::generateCeiling(size);
        case 3: return TextureGenerator::generateBrushedMetal(size);
        case 4: return TextureGenerator::generateAccent(size);
        case 5: return TextureGenerator::generateRustedMetal(size);
        case 6: return TextureGenerator::generateBrick(size);
        case 7: return TextureGenerator::generateWood(size);
        case 8: return TextureGenerator::generateHazardStripe(size);
        case 9: return TextureGenerator::generateSteelPanel(size);
        default: return TextureGenerator::generateLightPanel(size);
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Ortho mapping
// ---------------------------------------------------------------------------

glm::vec2 Editor::OrthoMapping::toScreen(const glm::vec2& world) const {
    float u = (world.x - center.x) * scale;
    float v = (world.y - center.y) * scale;
    if (view != AxisView::Top) v = -v;
    return glm::vec2(origin.x + size.x * 0.5f + u,
                     origin.y + size.y * 0.5f + v);
}

glm::vec2 Editor::OrthoMapping::toWorld(const ImVec2& screen) const {
    float u = (screen.x - origin.x - size.x * 0.5f) / scale;
    float v = (screen.y - origin.y - size.y * 0.5f) / scale;
    if (view != AxisView::Top) v = -v;
    return glm::vec2(center.x + u, center.y + v);
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

Editor::~Editor() {
    shutdown();
}

bool Editor::init() {
    GLuint vs = compileEditorShader(GL_VERTEX_SHADER, g_lineVs);
    GLuint fs = compileEditorShader(GL_FRAGMENT_SHADER, g_lineFs);
    if (!vs || !fs) return false;

    m_lineProgram = glCreateProgram();
    glAttachShader(m_lineProgram, vs);
    glAttachShader(m_lineProgram, fs);
    glLinkProgram(m_lineProgram);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = 0;
    glGetProgramiv(m_lineProgram, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[1024];
        GLsizei len;
        glGetProgramInfoLog(m_lineProgram, sizeof(log), &len, log);
        fprintf(stderr, "Editor line program link error: %.*s\n", len, log);
        return false;
    }

    m_lineViewProj = glGetUniformLocation(m_lineProgram, "uViewProj");
    m_lineCamPos = glGetUniformLocation(m_lineProgram, "uCamPos");
    m_lineDepth = glGetUniformLocation(m_lineProgram, "uDepth");
    m_lineResolution = glGetUniformLocation(m_lineProgram, "uResolution");
    m_lineUseDepth = glGetUniformLocation(m_lineProgram, "uUseDepth");

    glGenVertexArrays(1, &m_lineVao);
    glGenBuffers(1, &m_lineVbo);
    glBindVertexArray(m_lineVao);
    glBindBuffer(GL_ARRAY_BUFFER, m_lineVbo);
    glBufferData(GL_ARRAY_BUFFER, 16384 * sizeof(LineVertex), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVertex),
                          reinterpret_cast<void*>(offsetof(LineVertex, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(LineVertex),
                          reinterpret_cast<void*>(offsetof(LineVertex, color)));
    glBindVertexArray(0);

    buildMaterialPreviews();
    m_initialized = true;
    return true;
}

void Editor::shutdown() {
    for (GLuint tex : m_materialPreviews) {
        if (tex) glDeleteTextures(1, &tex);
    }
    m_materialPreviews.fill(0);
    if (m_lineProgram) glDeleteProgram(m_lineProgram);
    if (m_lineVao) glDeleteVertexArrays(1, &m_lineVao);
    if (m_lineVbo) glDeleteBuffers(1, &m_lineVbo);
    m_lineProgram = m_lineVao = m_lineVbo = 0;
    m_initialized = false;
}

void Editor::setMap(const MapData& map, const std::string& path) {
    m_map = map;
    m_mapPath = path;
    m_selectedBrushes.clear();
    m_selectedLight = -1;
    m_undoStack.clear();
    m_redoStack.clear();
    m_dragMode = DragMode::None;
    m_dragUndoPushed = false;
    m_modified = false;
    m_mapDirty = false;
    for (OrthoView& view : m_views) view.initialized = false;
    std::snprintf(m_pathBuffer, sizeof(m_pathBuffer), "%s", path.c_str());
}

void Editor::setActive(bool active) {
    m_active = active;
    if (!active) {
        cancelOrthoDrag();
        m_mouseLook = false;
        m_over3D = false;
    }
}

void Editor::enter(const glm::vec3& pos, float yaw, float pitch) {
    m_camera.pos = pos;
    m_camera.yaw = yaw;
    m_camera.pitch = pitch;
    m_active = true;
    m_mouseLook = false;
    for (OrthoView& view : m_views) view.initialized = false;
}

glm::vec3 Editor::cameraFwd() const {
    return glm::vec3(
        std::sin(m_camera.yaw) * std::cos(m_camera.pitch),
        std::sin(m_camera.pitch),
        std::cos(m_camera.yaw) * std::cos(m_camera.pitch));
}

glm::vec3 Editor::cameraRight() const {
    return glm::vec3(std::cos(m_camera.yaw), 0.0f, -std::sin(m_camera.yaw));
}

glm::vec3 Editor::cameraUp() const {
    return glm::normalize(glm::cross(cameraFwd(), cameraRight()));
}

void Editor::addMouseMotion(float dx, float dy) {
    if (!m_mouseLook) return;
    m_camera.yaw += dx * 0.002f;
    m_camera.pitch -= dy * 0.002f;
    m_camera.pitch = std::clamp(m_camera.pitch,
                                -glm::radians(89.0f), glm::radians(89.0f));
}

void Editor::setStatus(const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    m_status = buf;
    m_statusTimer = 4.0f;
}

bool Editor::consumeMapDirty() {
    bool dirty = m_mapDirty;
    m_mapDirty = false;
    return dirty;
}

bool Editor::consumePlayRequest() {
    bool p = m_playRequest;
    m_playRequest = false;
    return p;
}

bool Editor::consumeExitRequest() {
    bool p = m_exitRequest;
    m_exitRequest = false;
    return p;
}

bool Editor::consumeReloadRequest() {
    bool p = m_reloadRequest;
    m_reloadRequest = false;
    return p;
}

void Editor::markDirty() {
    m_mapDirty = true;
    m_modified = true;
}

float Editor::snapValue() const {
    int i = std::clamp(m_snapIndex, 0, 5);
    return kSnapLevels[i];
}

float Editor::snapFloat(float v, float snap) {
    if (snap <= 0.0f) return v;
    return std::floor(v / snap + 0.5f) * snap;
}

glm::vec3 Editor::snapVec(const glm::vec3& v) const {
    float s = snapValue();
    return glm::vec3(snapFloat(v.x, s), snapFloat(v.y, s), snapFloat(v.z, s));
}

// ---------------------------------------------------------------------------
// Selection helpers
// ---------------------------------------------------------------------------

void Editor::sanitizeSelection() {
    std::vector<int> clean;
    for (int idx : m_selectedBrushes) {
        if (idx >= 0 && idx < static_cast<int>(m_map.brushes.size()) &&
            std::find(clean.begin(), clean.end(), idx) == clean.end()) {
            clean.push_back(idx);
        }
    }
    m_selectedBrushes = std::move(clean);
    if (m_selectedLight >= static_cast<int>(m_map.lights.size())) {
        m_selectedLight = -1;
    }
}

Brush& Editor::primaryBrush() {
    return m_map.brushes[m_selectedBrushes.front()];
}

const Brush& Editor::primaryBrush() const {
    return m_map.brushes[m_selectedBrushes.front()];
}

glm::vec3 Editor::selectionCenter() const {
    if (m_selectedBrushes.empty()) return (m_map.roomMin + m_map.roomMax) * 0.5f;
    glm::vec3 mn(1e20f), mx(-1e20f);
    for (int idx : m_selectedBrushes) {
        const Brush& b = m_map.brushes[idx];
        mn = glm::min(mn, b.min);
        mx = glm::max(mx, b.max);
    }
    return (mn + mx) * 0.5f;
}

glm::vec3 Editor::selectionSize() const {
    if (m_selectedBrushes.empty()) return glm::vec3(0.0f);
    glm::vec3 mn(1e20f), mx(-1e20f);
    for (int idx : m_selectedBrushes) {
        const Brush& b = m_map.brushes[idx];
        mn = glm::min(mn, b.min);
        mx = glm::max(mx, b.max);
    }
    return mx - mn;
}

void Editor::selectBrush(int index, bool additive) {
    if (index < 0 || index >= static_cast<int>(m_map.brushes.size())) return;
    m_selectedLight = -1;
    if (!additive) m_selectedBrushes.clear();
    auto it = std::find(m_selectedBrushes.begin(), m_selectedBrushes.end(), index);
    if (additive) {
        if (it == m_selectedBrushes.end()) {
            m_selectedBrushes.push_back(index);
        } else {
            m_selectedBrushes.erase(it);
        }
    } else if (it == m_selectedBrushes.end()) {
        m_selectedBrushes.push_back(index);
    }
}

void Editor::selectLight(int index, bool additive) {
    if (index < 0 || index >= static_cast<int>(m_map.lights.size())) return;
    m_selectedBrushes.clear();
    m_selectedLight = index;
    (void)additive;
}

void Editor::clearSelection() {
    m_selectedBrushes.clear();
    m_selectedLight = -1;
}

void Editor::selectAll() {
    m_selectedBrushes.clear();
    for (int i = 0; i < static_cast<int>(m_map.brushes.size()); i++) {
        m_selectedBrushes.push_back(i);
    }
    m_selectedLight = -1;
}

// ---------------------------------------------------------------------------
// Undo / redo
// ---------------------------------------------------------------------------

void Editor::pushUndo() {
    Snapshot snap;
    snap.map = m_map;
    snap.brushes = m_selectedBrushes;
    snap.light = m_selectedLight;
    m_undoStack.push_back(std::move(snap));
    if (m_undoStack.size() > 64) {
        m_undoStack.erase(m_undoStack.begin());
    }
    m_redoStack.clear();
}

void Editor::undo() {
    if (m_undoStack.empty()) return;
    Snapshot current;
    current.map = m_map;
    current.brushes = m_selectedBrushes;
    current.light = m_selectedLight;
    m_redoStack.push_back(std::move(current));

    Snapshot snap = std::move(m_undoStack.back());
    m_undoStack.pop_back();
    m_map = std::move(snap.map);
    m_selectedBrushes = std::move(snap.brushes);
    m_selectedLight = snap.light;
    sanitizeSelection();
    markDirty();
    setStatus("Undo");
}

void Editor::redo() {
    if (m_redoStack.empty()) return;
    Snapshot current;
    current.map = m_map;
    current.brushes = m_selectedBrushes;
    current.light = m_selectedLight;
    m_undoStack.push_back(std::move(current));

    Snapshot snap = std::move(m_redoStack.back());
    m_redoStack.pop_back();
    m_map = std::move(snap.map);
    m_selectedBrushes = std::move(snap.brushes);
    m_selectedLight = snap.light;
    sanitizeSelection();
    markDirty();
    setStatus("Redo");
}

void Editor::deleteSelection() {
    if (m_selectedBrushes.empty() && m_selectedLight < 0) return;
    pushUndo();
    std::vector<int> sorted = m_selectedBrushes;
    std::sort(sorted.begin(), sorted.end(), std::greater<int>());
    for (int idx : sorted) {
        if (idx >= 0 && idx < static_cast<int>(m_map.brushes.size())) {
            m_map.brushes.erase(m_map.brushes.begin() + idx);
        }
    }
    if (m_selectedLight >= 0 && m_selectedLight < static_cast<int>(m_map.lights.size())) {
        m_map.lights.erase(m_map.lights.begin() + m_selectedLight);
    }
    clearSelection();
    markDirty();
    setStatus("Deleted selection");
}

void Editor::duplicateSelection() {
    if (m_selectedBrushes.empty() && m_selectedLight < 0) return;
    pushUndo();
    std::vector<int> newSelection;
    float offset = snapValue();
    for (int idx : m_selectedBrushes) {
        if (idx < 0 || idx >= static_cast<int>(m_map.brushes.size())) continue;
        Brush copy = m_map.brushes[idx];
        copy.min += glm::vec3(offset, 0.0f, offset);
        copy.max += glm::vec3(offset, 0.0f, offset);
        m_map.brushes.push_back(copy);
        newSelection.push_back(static_cast<int>(m_map.brushes.size()) - 1);
    }
    m_selectedBrushes = newSelection;
    if (m_selectedLight >= 0 && m_selectedLight < static_cast<int>(m_map.lights.size())) {
        LightDef copy = m_map.lights[m_selectedLight];
        copy.position += glm::vec3(offset, 0.0f, offset);
        m_map.lights.push_back(copy);
        m_selectedLight = static_cast<int>(m_map.lights.size()) - 1;
    }
    markDirty();
    setStatus("Duplicated selection");
}

void Editor::nudgeSelection(const glm::vec3& delta) {
    if (m_selectedBrushes.empty()) return;
    pushUndo();
    for (int idx : m_selectedBrushes) {
        Brush& b = m_map.brushes[idx];
        b.min += delta;
        b.max += delta;
    }
    markDirty();
}

void Editor::setSpawnToCamera() {
    pushUndo();
    m_map.playerSpawn = m_camera.pos;
    m_map.playerYaw = glm::degrees(m_camera.yaw);
    markDirty();
    setStatus("Spawn moved to camera");
}

void Editor::newDocument(bool empty) {
    MapData map;
    map.roomMin = glm::vec3(-8.0f, 0.0f, -8.0f);
    map.roomMax = glm::vec3(8.0f, 5.0f, 8.0f);
    map.playerSpawn = glm::vec3(0.0f, 1.0f, -6.0f);
    map.env = Environment{};
    if (!empty) {
        map = MapFile::createDefaultMap();
    } else {
        LightDef l;
        l.position = glm::vec3(0.0f, 4.4f, 0.0f);
        l.color = glm::vec3(1.0f, 0.85f, 0.65f);
        l.intensity = 45.0f;
        l.radius = 0.5f;
        map.lights.push_back(l);
    }
    setMap(map, "maps/untitled.rtmap");
    markDirty();
    m_camera.pos = glm::vec3(0.0f, 1.7f, -6.0f);
    m_camera.yaw = 0.0f;
    m_camera.pitch = 0.0f;
    setStatus(empty ? "New empty map" : "New default map");
}

void Editor::loadDocument(const std::string& path) {
    MapData map;
    if (!MapFile::load(path, map)) {
        setStatus("Failed to load %s", path.c_str());
        return;
    }
    setMap(map, path);
    markDirty();
    setStatus("Loaded %s (%d brushes, %d lights)",
              path.c_str(), static_cast<int>(map.brushes.size()),
              static_cast<int>(map.lights.size()));
}

void Editor::saveDocument(const std::string& path) {
    if (path.empty()) {
        m_showSaveAsDialog = true;
        return;
    }
    ensureParentDirs(path);
    if (!MapFile::save(m_map, path)) {
        setStatus("Failed to save %s", path.c_str());
        return;
    }
    m_mapPath = path;
    std::snprintf(m_pathBuffer, sizeof(m_pathBuffer), "%s", path.c_str());
    m_modified = false;
    setStatus("Saved %s", path.c_str());
}

void Editor::reloadDocument() {
    if (m_mapPath.empty()) return;
    MapData map;
    if (!MapFile::load(m_mapPath, map)) {
        setStatus("Reload failed: %s", m_mapPath.c_str());
        return;
    }
    m_map = map;
    sanitizeSelection();
    m_modified = false;
    markDirty();
    for (OrthoView& view : m_views) view.initialized = false;
    setStatus("Reloaded %s", m_mapPath.c_str());
}

// ---------------------------------------------------------------------------
// Keyboard
// ---------------------------------------------------------------------------

void Editor::handleKey(const SDL_KeyboardEvent& key) {
    if (!m_active) return;
    if (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput && !m_mouseLook) {
        return;
    }

    bool ctrl = (key.keysym.mod & KMOD_CTRL) != 0;
    bool shift = (key.keysym.mod & KMOD_SHIFT) != 0;

    if (ctrl && key.keysym.sym == SDLK_s) {
        if (shift || m_mapPath.empty() || m_mapPath.find("untitled") != std::string::npos) {
            m_showSaveAsDialog = true;
        } else {
            saveDocument(m_mapPath);
        }
        return;
    }
    if (ctrl && key.keysym.sym == SDLK_z) {
        if (shift) redo(); else undo();
        return;
    }
    if (ctrl && key.keysym.sym == SDLK_y) { redo(); return; }
    if (ctrl && key.keysym.sym == SDLK_d) { duplicateSelection(); return; }
    if (ctrl && key.keysym.sym == SDLK_a) { selectAll(); return; }
    if (ctrl && key.keysym.sym == SDLK_n) { newDocument(true); return; }
    if (ctrl && key.keysym.sym == SDLK_o) { m_showOpenDialog = true; return; }
    if (ctrl && key.keysym.sym == SDLK_r) { m_reloadRequest = true; return; }

    if (key.keysym.sym == SDLK_DELETE || key.keysym.sym == SDLK_BACKSPACE) {
        deleteSelection();
        return;
    }
    if (key.keysym.sym == SDLK_1) { m_tool = Tool::Select; return; }
    if (key.keysym.sym == SDLK_2) { m_tool = Tool::CreateBrush; return; }
    if (key.keysym.sym == SDLK_3) { m_tool = Tool::CreateLight; return; }
    if (key.keysym.sym == SDLK_b) { m_tool = Tool::CreateBrush; return; }
    if (key.keysym.sym == SDLK_j) { m_tool = Tool::CreateLight; return; }
    if (key.keysym.sym == SDLK_v) { m_tool = Tool::Select; return; }
    if (key.keysym.sym == SDLK_f) { fitAllViews(); return; }
    if (key.keysym.sym == SDLK_p) { setSpawnToCamera(); return; }
    if (key.keysym.sym == SDLK_ESCAPE) { clearSelection(); return; }
    if (key.keysym.sym == SDLK_LEFTBRACKET) {
        m_snapIndex = std::max(0, m_snapIndex - 1);
        setStatus("Snap %.3g", snapValue());
        return;
    }
    if (key.keysym.sym == SDLK_RIGHTBRACKET) {
        m_snapIndex = std::min(5, m_snapIndex + 1);
        setStatus("Snap %.3g", snapValue());
        return;
    }

    // Arrow-key nudging in the ground plane.
    float step = snapValue();
    if (key.keysym.sym == SDLK_LEFT) { nudgeSelection(glm::vec3(-step, 0, 0)); return; }
    if (key.keysym.sym == SDLK_RIGHT) { nudgeSelection(glm::vec3(step, 0, 0)); return; }
    if (key.keysym.sym == SDLK_UP) { nudgeSelection(glm::vec3(0, 0, -step)); return; }
    if (key.keysym.sym == SDLK_DOWN) { nudgeSelection(glm::vec3(0, 0, step)); return; }
    if (key.keysym.sym == SDLK_PAGEUP) { nudgeSelection(glm::vec3(0, step, 0)); return; }
    if (key.keysym.sym == SDLK_PAGEDOWN) { nudgeSelection(glm::vec3(0, -step, 0)); return; }

    if (key.keysym.sym == SDLK_m) {
        if (!m_selectedBrushes.empty()) {
            pushUndo();
            int next = (primaryBrush().faceMaterials[0] + 1) % kNumMaterials;
            for (int idx : m_selectedBrushes) {
                m_map.brushes[idx].setMaterial(next);
            }
            markDirty();
            setStatus("Material: %s", kMaterialNames[next]);
        } else if (m_selectedLight >= 0) {
            pushUndo();
            LightDef& l = m_map.lights[m_selectedLight];
            static const glm::vec3 presets[] = {
                {1.0f, 0.82f, 0.65f}, {0.75f, 0.88f, 1.0f},
                {1.0f, 0.20f, 0.10f}, {0.25f, 1.0f, 0.35f},
                {0.25f, 0.45f, 1.0f}, {1.0f, 0.65f, 0.20f},
            };
            int best = 0;
            float bestError = 1e20f;
            for (int i = 0; i < 6; i++) {
                float err = glm::length(l.color - presets[i]);
                if (err < bestError) { bestError = err; best = i; }
            }
            l.color = presets[(best + 1) % 6];
            markDirty();
        }
    }
}

void Editor::update(float dt, const uint8_t* keys, bool mouseLook) {
    if (!m_active) return;
    dt = std::min(dt, 0.05f);
    if (m_statusTimer > 0.0f) m_statusTimer -= dt;

    bool keyboardFree = !ImGui::GetCurrentContext() ||
                        !ImGui::GetIO().WantTextInput || mouseLook;
    if (!keyboardFree) return;

    glm::vec3 fwd = cameraFwd();
    glm::vec3 right = cameraRight();
    glm::vec3 wish(0.0f);
    if (keys[SDL_SCANCODE_W]) wish += fwd;
    if (keys[SDL_SCANCODE_S]) wish -= fwd;
    if (keys[SDL_SCANCODE_D]) wish += right;
    if (keys[SDL_SCANCODE_A]) wish -= right;
    if (keys[SDL_SCANCODE_SPACE]) wish.y += 1.0f;
    if (keys[SDL_SCANCODE_C]) wish.y -= 1.0f;

    float boost = keys[SDL_SCANCODE_LSHIFT] ? 3.0f : 1.0f;
    float len = glm::length(wish);
    if (len > 0.0f) {
        m_camera.pos += (wish / len) * m_flySpeed * boost * dt;
    }
    m_camera.pitch = std::clamp(m_camera.pitch,
                                -glm::radians(89.0f), glm::radians(89.0f));
}

// ---------------------------------------------------------------------------
// Material previews
// ---------------------------------------------------------------------------

void Editor::buildMaterialPreviews() {
    const int size = 64;
    for (int i = 0; i < kNumMaterials; i++) {
        std::vector<uint8_t> data = generatePreviewData(i, size);
        GLuint tex = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, size, size, 0,
                     GL_RGB, GL_UNSIGNED_BYTE, data.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_materialPreviews[i] = tex;
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Editor::updatePreviewTexture(int mat) {
    if (mat < 0 || mat >= kNumMaterials || !m_materialPreviews[mat]) return;
    const int size = 64;
    std::vector<uint8_t> data = generatePreviewData(mat, size);
    glBindTexture(GL_TEXTURE_2D, m_materialPreviews[mat]);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size, size, GL_RGB,
                    GL_UNSIGNED_BYTE, data.data());
}

const char* Editor::materialName(int mat) {
    if (mat < 0 || mat >= kNumMaterials) return "Unknown";
    return kMaterialNames[mat];
}

glm::vec4 Editor::materialColor(int mat) {
    if (mat < 0 || mat >= kNumMaterials) return glm::vec4(1.0f);
    const ImVec4& c = kMaterialSwatches[mat];
    return glm::vec4(c.x, c.y, c.z, c.w);
}

// ---------------------------------------------------------------------------
// Ortho projection / fitting
// ---------------------------------------------------------------------------

glm::vec2 Editor::projectOrtho(const glm::vec3& p, AxisView view) {
    switch (view) {
        case AxisView::Top: return glm::vec2(p.x, p.z);
        case AxisView::Front: return glm::vec2(p.x, p.y);
        default: return glm::vec2(p.z, p.y);
    }
}

glm::vec3 Editor::absorbOrtho(const glm::vec2& p, const glm::vec3& reference,
                              AxisView view) {
    switch (view) {
        case AxisView::Top: return glm::vec3(p.x, reference.y, p.y);
        case AxisView::Front: return glm::vec3(p.x, p.y, reference.z);
        default: return glm::vec3(reference.x, p.y, p.x);
    }
}

Editor::OrthoMapping Editor::makeMapping(AxisView view, const ImVec2& origin,
                                         const ImVec2& size) const {
    OrthoMapping m;
    m.origin = origin;
    m.size = size;
    m.view = view;
    m.center = m_views[static_cast<int>(view)].center;
    m.scale = m_views[static_cast<int>(view)].scale;
    return m;
}

void Editor::fitView(AxisView view) {
    OrthoView& v = m_views[static_cast<int>(view)];
    glm::vec2 mn = projectOrtho(m_map.roomMin, view);
    glm::vec2 mx = projectOrtho(m_map.roomMax, view);
    for (const Brush& b : m_map.brushes) {
        mn = glm::min(mn, projectOrtho(b.min, view));
        mx = glm::max(mx, projectOrtho(b.max, view));
    }
    glm::vec2 range = glm::max(mx - mn, glm::vec2(2.0f));
    v.center = (mn + mx) * 0.5f;
    float sx = v.canvasSize.x / range.x;
    float sy = v.canvasSize.y / range.y;
    v.scale = std::clamp(std::min(sx, sy) * 0.82f, 1.0f, 500.0f);
    v.initialized = true;
}

void Editor::fitAllViews() {
    for (int i = 0; i < 3; i++) fitView(static_cast<AxisView>(i));
    setStatus("Fitted views");
}

// ---------------------------------------------------------------------------
// Ortho drawing
// ---------------------------------------------------------------------------

void Editor::drawOrthoContents(const OrthoMapping& map, ImDrawList* dl,
                               bool hovered) {
    ImU32 bg = ImGui::GetColorU32(ImVec4(0.035f, 0.040f, 0.055f, 1.0f));
    dl->AddRectFilled(ImVec2(map.origin.x, map.origin.y),
                      ImVec2(map.origin.x + map.size.x, map.origin.y + map.size.y),
                      bg);

    // Visible world bounds.
    glm::vec2 w0 = map.toWorld(ImVec2(map.origin.x, map.origin.y));
    glm::vec2 w1 = map.toWorld(ImVec2(map.origin.x + map.size.x,
                                     map.origin.y + map.size.y));
    glm::vec2 wmin = glm::min(w0, w1);
    glm::vec2 wmax = glm::max(w0, w1);

    if (m_showGrid) {
        float step = snapValue();
        while (step * map.scale < 10.0f && step < 64.0f) step *= 2.0f;
        float startU = std::floor(wmin.x / step) * step;
        float startV = std::floor(wmin.y / step) * step;
        int major = 5;
        int countU = static_cast<int>((wmax.x - startU) / step) + 2;
        int countV = static_cast<int>((wmax.y - startV) / step) + 2;
        for (int i = 0; i < countU; i++) {
            float u = startU + i * step;
            glm::vec2 a = map.toScreen(glm::vec2(u, wmin.y));
            glm::vec2 b = map.toScreen(glm::vec2(u, wmax.y));
            bool isMajor = std::abs(std::fmod(u / step, static_cast<float>(major))) < 0.01f;
            ImU32 col = colorU32(isMajor ? kGridMajor : kGridMinor);
            dl->AddLine(ImVec2(a.x, a.y), ImVec2(b.x, b.y), col, 1.0f);
        }
        for (int i = 0; i < countV; i++) {
            float v = startV + i * step;
            glm::vec2 a = map.toScreen(glm::vec2(wmin.x, v));
            glm::vec2 b = map.toScreen(glm::vec2(wmax.x, v));
            bool isMajor = std::abs(std::fmod(v / step, static_cast<float>(major))) < 0.01f;
            ImU32 col = colorU32(isMajor ? kGridMajor : kGridMinor);
            dl->AddLine(ImVec2(a.x, a.y), ImVec2(b.x, b.y), col, 1.0f);
        }
    }

    // Room outline.
    glm::vec2 rmn = projectOrtho(m_map.roomMin, map.view);
    glm::vec2 rmx = projectOrtho(m_map.roomMax, map.view);
    glm::vec2 r0 = map.toScreen(rmn);
    glm::vec2 r1 = map.toScreen(rmx);
    ImVec2 ra(std::min(r0.x, r1.x), std::min(r0.y, r1.y));
    ImVec2 rb(std::max(r0.x, r1.x), std::max(r0.y, r1.y));
    dl->AddRectFilled(ra, rb, ImGui::GetColorU32(ImVec4(0.10f, 0.12f, 0.16f, 0.35f)));
    dl->AddRect(ra, rb, colorU32(kRoomLine), 0.0f, 0, 1.0f);

    // Brushes.
    for (int i = 0; i < static_cast<int>(m_map.brushes.size()); i++) {
        const Brush& b = m_map.brushes[i];
        glm::vec2 mn = projectOrtho(b.min, map.view);
        glm::vec2 mx = projectOrtho(b.max, map.view);
        glm::vec2 a = map.toScreen(mn);
        glm::vec2 c = map.toScreen(mx);
        ImVec2 p0(std::min(a.x, c.x), std::min(a.y, c.y));
        ImVec2 p1(std::max(a.x, c.x), std::max(a.y, c.y));
        if (p1.x < map.origin.x || p0.x > map.origin.x + map.size.x ||
            p1.y < map.origin.y || p0.y > map.origin.y + map.size.y) {
            continue;
        }
        bool selected = std::find(m_selectedBrushes.begin(), m_selectedBrushes.end(), i)
                        != m_selectedBrushes.end();
        glm::vec4 mc = materialColor(b.faceMaterials[0]);
        ImU32 fill = ImGui::GetColorU32(ImVec4(mc.r, mc.g, mc.b, selected ? 0.45f : 0.24f));
        ImU32 outline = selected ? colorU32(kSelection)
                                 : ImGui::GetColorU32(ImVec4(mc.r, mc.g, mc.b, 0.9f));
        dl->AddRectFilled(p0, p1, fill);
        dl->AddRect(p0, p1, outline, 0.0f, 0, selected ? 2.0f : 1.0f);
        if ((p1.x - p0.x) > 42.0f && (p1.y - p0.y) > 14.0f) {
            dl->AddText(ImVec2(p0.x + 4.0f, p0.y + 2.0f),
                        ImGui::GetColorU32(ImVec4(1, 1, 1, 0.8f)),
                        std::to_string(i).c_str());
        }
    }

    // Selection handles for the primary brush.
    if (m_selectedBrushes.size() == 1 && m_dragMode != DragMode::CreateBrush) {
        const Brush& b = primaryBrush();
        glm::vec2 mn = projectOrtho(b.min, map.view);
        glm::vec2 mx = projectOrtho(b.max, map.view);
        glm::vec2 corners[4] = {
            glm::vec2(mn.x, mn.y), glm::vec2(mx.x, mn.y),
            glm::vec2(mn.x, mx.y), glm::vec2(mx.x, mx.y),
        };
        for (const glm::vec2& w : corners) {
            glm::vec2 s = map.toScreen(w);
            dl->AddRectFilled(ImVec2(s.x - 4, s.y - 4), ImVec2(s.x + 4, s.y + 4),
                              ImGui::GetColorU32(ImVec4(1, 0.9f, 0.3f, 1)));
            dl->AddRect(ImVec2(s.x - 4, s.y - 4), ImVec2(s.x + 4, s.y + 4),
                        ImGui::GetColorU32(ImVec4(0.2f, 0.15f, 0.0f, 1)));
        }
    }

    // Lights.
    if (m_showLights) {
        for (int i = 0; i < static_cast<int>(m_map.lights.size()); i++) {
            const LightDef& l = m_map.lights[i];
            glm::vec2 w = projectOrtho(l.position, map.view);
            glm::vec2 s = map.toScreen(w);
            ImVec4 lc(l.color.r, l.color.g, l.color.b, 1.0f);
            ImU32 col = ImGui::GetColorU32(lc);
            float radius = (m_selectedLight == i) ? 8.0f : 5.0f;
            dl->AddCircle(ImVec2(s.x, s.y), radius, col, 16, 2.0f);
            dl->AddLine(ImVec2(s.x - radius - 2, s.y), ImVec2(s.x + radius + 2, s.y), col);
            dl->AddLine(ImVec2(s.x, s.y - radius - 2), ImVec2(s.x, s.y + radius + 2), col);
            if (l.type == LightType::Spot) {
                glm::vec2 d = projectOrtho(l.direction, map.view);
                float len = glm::length(d);
                if (len > 1e-4f) {
                    d /= len;
                    glm::vec2 e = map.toScreen(w + d * 2.0f);
                    dl->AddLine(ImVec2(s.x, s.y), ImVec2(e.x, e.y), col, 1.5f);
                }
            }
        }
    }

    // Spawn marker.
    {
        glm::vec2 s = map.toScreen(projectOrtho(m_map.playerSpawn, map.view));
        ImU32 col = colorU32(kSpawnColor);
        dl->AddCircle(ImVec2(s.x, s.y), 6.0f, col, 16, 2.0f);
        float yaw = glm::radians(m_map.playerYaw);
        glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw));
        glm::vec2 d = projectOrtho(fwd, map.view);
        float dl2 = glm::length(d);
        if (dl2 > 1e-4f) {
            d /= dl2;
            dl->AddLine(ImVec2(s.x, s.y), ImVec2(s.x + d.x * 22, s.y + d.y * 22), col, 2.0f);
        }
    }

    // Creation preview.
    if (m_dragMode == DragMode::CreateBrush && m_dragView == map.view) {
        glm::vec2 a = map.toScreen(m_createStart);
        glm::vec2 b = map.toScreen(m_createCurrent);
        ImVec2 p0(std::min(a.x, b.x), std::min(a.y, b.y));
        ImVec2 p1(std::max(a.x, b.x), std::max(a.y, b.y));
        dl->AddRectFilled(p0, p1, colorU32(kSelectionSoft));
        dl->AddRect(p0, p1, colorU32(kSelection), 0.0f, 0, 2.0f);
    }

    // Border.
    dl->AddRect(ImVec2(map.origin.x, map.origin.y),
                ImVec2(map.origin.x + map.size.x, map.origin.y + map.size.y),
                ImGui::GetColorU32(ImVec4(0.4f, 0.45f, 0.55f, 0.7f)));

    if (!hovered && m_map.brushes.empty()) {
        dl->AddText(ImVec2(map.origin.x + 12, map.origin.y + 12),
                    ImGui::GetColorU32(ImVec4(0.8f, 0.8f, 0.85f, 0.9f)),
                    "Empty map - drag with the Brush tool to build");
    }
}

// ---------------------------------------------------------------------------
// Ortho interaction
// ---------------------------------------------------------------------------

void Editor::drawOrthoPane(AxisView view, const char* title, const ImVec2& size) {
    ImGui::PushID(title);
    ImGui::BeginChild(title, size, ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    ImGui::TextUnformatted(title);
    ImGui::SameLine();
    static const char* axisHints[3] = {"X / Z", "X / Y", "Z / Y"};
    ImGui::TextDisabled("%s", axisHints[static_cast<int>(view)]);

    ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    if (avail.x < 24.0f || avail.y < 24.0f) {
        ImGui::EndChild();
        ImGui::PopID();
        return;
    }

    OrthoView& viewState = m_views[static_cast<int>(view)];
    viewState.canvasSize = avail;
    if (!viewState.initialized) fitView(view);

    ImGui::InvisibleButton("##canvas", avail,
                           ImGuiButtonFlags_MouseButtonLeft |
                           ImGuiButtonFlags_MouseButtonMiddle |
                           ImGuiButtonFlags_MouseButtonRight);
    bool hovered = ImGui::IsItemHovered();

    OrthoMapping mapping = makeMapping(view, canvasPos, avail);
    handleOrthoInput(mapping, hovered);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(canvasPos,
                     ImVec2(canvasPos.x + avail.x, canvasPos.y + avail.y), true);
    drawOrthoContents(mapping, dl, hovered);
    dl->PopClipRect();

    ImGui::EndChild();
    ImGui::PopID();
}

void Editor::handleOrthoInput(const OrthoMapping& map, bool hovered) {
    ImGuiIO& io = ImGui::GetIO();
    bool mouseValid = ImGui::IsMousePosValid(&io.MousePos);
    glm::vec2 world = map.toWorld(io.MousePos);
    AxisView view = map.view;

    // Zoom around the cursor.
    if (hovered && m_dragMode == DragMode::None && io.MouseWheel != 0.0f) {
        OrthoView& v = m_views[static_cast<int>(view)];
        glm::vec2 before = map.toWorld(io.MousePos);
        v.scale = std::clamp(v.scale * std::pow(1.18f, io.MouseWheel), 2.0f, 400.0f);
        OrthoMapping updated = map;
        updated.scale = v.scale;
        glm::vec2 after = updated.toWorld(io.MousePos);
        v.center += before - after;
        v.initialized = true;
    }

    // Begin pan with middle or right mouse.
    if (hovered && m_dragMode == DragMode::None &&
        (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) ||
         ImGui::IsMouseClicked(ImGuiMouseButton_Right))) {
        m_dragMode = DragMode::Pan;
        m_dragView = view;
        m_panStart = glm::vec2(io.MousePos.x, io.MousePos.y);
        m_panCenter = m_views[static_cast<int>(view)].center;
    }

    if (m_dragMode == DragMode::Pan && m_dragView == view) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) ||
            ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
            OrthoView& v = m_views[static_cast<int>(view)];
            float du = (io.MousePos.x - m_panStart.x) / v.scale;
            float dv = (io.MousePos.y - m_panStart.y) / v.scale;
            if (view != AxisView::Top) dv = -dv;
            v.center = m_panCenter - glm::vec2(du, dv);
        } else {
            m_dragMode = DragMode::None;
        }
        return;
    }

    // Begin a document drag.
    if (hovered && m_dragMode == DragMode::None &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (m_tool == Tool::CreateLight) {
            glm::vec3 center = (m_map.roomMin + m_map.roomMax) * 0.5f;
            glm::vec3 pos = absorbOrtho(world, center, view);
            if (view == AxisView::Top) pos.y = m_map.roomMax.y - 0.45f;
            pushUndo();
            LightDef l;
            l.position = pos;
            l.color = glm::vec3(1.0f, 0.82f, 0.62f);
            l.intensity = 45.0f;
            l.radius = 0.5f;
            m_map.lights.push_back(l);
            m_selectedBrushes.clear();
            m_selectedLight = static_cast<int>(m_map.lights.size()) - 1;
            markDirty();
            setStatus("Placed point light");
            return;
        }

        if (m_tool == Tool::CreateBrush) {
            m_dragMode = DragMode::CreateBrush;
            m_dragView = view;
            m_createStart = world;
            m_createCurrent = world;
            return;
        }

        // Handle drag first (resize).
        if (m_selectedBrushes.size() == 1) {
            const Brush& b = primaryBrush();
            glm::vec2 mn = projectOrtho(b.min, view);
            glm::vec2 mx = projectOrtho(b.max, view);
            glm::vec2 corners[4] = {
                glm::vec2(mn.x, mn.y), glm::vec2(mx.x, mn.y),
                glm::vec2(mn.x, mx.y), glm::vec2(mx.x, mx.y),
            };
            int corner = -1;
            for (int i = 0; i < 4; i++) {
                glm::vec2 s = map.toScreen(corners[i]);
                float dx = io.MousePos.x - s.x;
                float dy = io.MousePos.y - s.y;
                if (dx * dx + dy * dy < 49.0f) {
                    corner = i;
                    break;
                }
            }
            if (corner >= 0) {
                m_dragMode = DragMode::ResizeBrush;
                m_dragView = view;
                m_dragCorner = (corner & 1) | ((corner & 2));
                m_dragStartWorld = world;
                m_dragStartBrushes.clear();
                m_dragStartBrushes.push_back(b);
                m_dragPrimary = 0;
                pushUndo();
                m_dragUndoPushed = true;
                return;
            }
        }

        // Pick a brush (topmost = smallest projected area).
        int hit = -1;
        float bestArea = 1e30f;
        for (int i = 0; i < static_cast<int>(m_map.brushes.size()); i++) {
            const Brush& b = m_map.brushes[i];
            glm::vec2 mn = projectOrtho(b.min, view);
            glm::vec2 mx = projectOrtho(b.max, view);
            float u0 = std::min(mn.x, mx.x), u1 = std::max(mn.x, mx.x);
            float v0 = std::min(mn.y, mx.y), v1 = std::max(mn.y, mx.y);
            if (world.x >= u0 && world.x <= u1 &&
                world.y >= v0 && world.y <= v1) {
                float area = (u1 - u0) * (v1 - v0);
                if (area < bestArea) {
                    bestArea = area;
                    hit = i;
                }
            }
        }

        if (hit < 0) {
            if (!io.KeyCtrl && !io.KeyShift) clearSelection();
            return;
        }

        bool alreadySelected =
            std::find(m_selectedBrushes.begin(), m_selectedBrushes.end(), hit)
            != m_selectedBrushes.end();
        if (!alreadySelected || io.KeyCtrl || io.KeyShift) {
            selectBrush(hit, io.KeyCtrl || io.KeyShift);
        }
        if (m_selectedBrushes.empty()) return;

        m_dragMode = DragMode::MoveBrush;
        m_dragView = view;
        m_dragStartWorld = world;
        m_dragStartBrushes.clear();
        for (int idx : m_selectedBrushes) {
            m_dragStartBrushes.push_back(m_map.brushes[idx]);
        }
        m_dragPrimary = 0;
        pushUndo();
        m_dragUndoPushed = true;
        return;
    }

    // Continue drags.
    if (m_dragMode == DragMode::MoveBrush && m_dragView == view) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            endOrthoDrag(map);
            return;
        }
        glm::vec2 d2 = world - m_dragStartWorld;
        const Brush& start = m_dragStartBrushes[m_dragPrimary];
        glm::vec3 snapped = start.min;
        if (view == AxisView::Top) {
            snapped.x = snapFloat(start.min.x + d2.x, snapValue());
            snapped.z = snapFloat(start.min.z + d2.y, snapValue());
        } else if (view == AxisView::Front) {
            snapped.x = snapFloat(start.min.x + d2.x, snapValue());
            snapped.y = snapFloat(start.min.y + d2.y, snapValue());
        } else {
            snapped.z = snapFloat(start.min.z + d2.x, snapValue());
            snapped.y = snapFloat(start.min.y + d2.y, snapValue());
        }
        glm::vec3 apply = snapped - start.min;
        for (size_t i = 0; i < m_dragStartBrushes.size() &&
                           i < m_selectedBrushes.size(); i++) {
            int idx = m_selectedBrushes[i];
            m_map.brushes[idx].min = m_dragStartBrushes[i].min + apply;
            m_map.brushes[idx].max = m_dragStartBrushes[i].max + apply;
        }
        markDirty();
        return;
    }

    if (m_dragMode == DragMode::ResizeBrush && m_dragView == view) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            endOrthoDrag(map);
            return;
        }
        if (m_dragStartBrushes.empty() || m_selectedBrushes.empty()) return;
        Brush& b = m_map.brushes[m_selectedBrushes[0]];
        const Brush& start = m_dragStartBrushes[0];
        glm::vec2 target = world;
        target.x = snapFloat(target.x, snapValue());
        target.y = snapFloat(target.y, snapValue());

        b = start;
        if (view == AxisView::Top) {
            if (m_dragCorner & 1) b.max.x = std::max(target.x, b.min.x + kMinBrushSize);
            else b.min.x = std::min(target.x, b.max.x - kMinBrushSize);
            if (m_dragCorner & 2) b.max.z = std::max(target.y, b.min.z + kMinBrushSize);
            else b.min.z = std::min(target.y, b.max.z - kMinBrushSize);
        } else if (view == AxisView::Front) {
            if (m_dragCorner & 1) b.max.x = std::max(target.x, b.min.x + kMinBrushSize);
            else b.min.x = std::min(target.x, b.max.x - kMinBrushSize);
            if (m_dragCorner & 2) b.max.y = std::max(target.y, b.min.y + kMinBrushSize);
            else b.min.y = std::min(target.y, b.max.y - kMinBrushSize);
        } else {
            if (m_dragCorner & 1) b.max.z = std::max(target.x, b.min.z + kMinBrushSize);
            else b.min.z = std::min(target.x, b.max.z - kMinBrushSize);
            if (m_dragCorner & 2) b.max.y = std::max(target.y, b.min.y + kMinBrushSize);
            else b.min.y = std::min(target.y, b.max.y - kMinBrushSize);
        }
        markDirty();
        return;
    }

    if (m_dragMode == DragMode::CreateBrush && m_dragView == view) {
        m_createCurrent = world;
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            endOrthoDrag(map);
        }
        return;
    }

    (void)mouseValid;
}

void Editor::endOrthoDrag(const OrthoMapping& map) {
    if (m_dragMode == DragMode::CreateBrush) {
        glm::vec2 mn = glm::min(m_createStart, m_createCurrent);
        glm::vec2 mx = glm::max(m_createStart, m_createCurrent);
        if (mx.x - mn.x >= kMinBrushSize && mx.y - mn.y >= kMinBrushSize) {
            pushUndo();
            glm::vec3 center = (m_map.roomMin + m_map.roomMax) * 0.5f;
            glm::vec3 bmin;
            glm::vec3 bmax;
            if (map.view == AxisView::Top) {
                bmin = glm::vec3(mn.x, m_map.roomMin.y, mn.y);
                bmax = glm::vec3(mx.x, m_map.roomMin.y + std::max(0.1f, m_newBrushHeight), mx.y);
            } else if (map.view == AxisView::Front) {
                bmin = glm::vec3(mn.x, mn.y, center.z - 1.5f);
                bmax = glm::vec3(mx.x, mx.y, center.z + 1.5f);
            } else {
                bmin = glm::vec3(center.x - 1.5f, mn.y, mn.x);
                bmax = glm::vec3(center.x + 1.5f, mx.y, mx.x);
            }
            bmin = glm::max(bmin, m_map.roomMin);
            bmax = glm::min(bmax, m_map.roomMax);
            if (bmax.x - bmin.x >= kMinBrushSize &&
                bmax.y - bmin.y >= kMinBrushSize &&
                bmax.z - bmin.z >= kMinBrushSize) {
                Brush b;
                b.min = bmin;
                b.max = bmax;
                b.setMaterial(m_newBrushMaterial);
                b.roughness = 0.7f;
                m_map.brushes.push_back(b);
                m_selectedBrushes.clear();
                m_selectedBrushes.push_back(static_cast<int>(m_map.brushes.size()) - 1);
                m_selectedLight = -1;
                markDirty();
                setStatus("Created brush");
            }
        }
    }
    m_dragMode = DragMode::None;
    m_dragCorner = -1;
    m_dragStartBrushes.clear();
    m_dragUndoPushed = false;
}

void Editor::cancelOrthoDrag() {
    if (m_dragUndoPushed) {
        // The gesture already pushed an undo snapshot; leaving the geometry
        // where it is is less surprising than silently reverting it.
    }
    m_dragMode = DragMode::None;
    m_dragCorner = -1;
    m_dragStartBrushes.clear();
    m_dragUndoPushed = false;
}

// ---------------------------------------------------------------------------
// 3D picking and input
// ---------------------------------------------------------------------------

bool Editor::rayBrush(const glm::vec3& ro, const glm::vec3& rd, const Brush& b,
                      float* t) const {
    float tmin = 0.0f;
    float tmax = 1e30f;
    for (int a = 0; a < 3; a++) {
        if (std::abs(rd[a]) < 1e-8f) {
            if (ro[a] < b.min[a] || ro[a] > b.max[a]) return false;
        } else {
            float inv = 1.0f / rd[a];
            float t1 = (b.min[a] - ro[a]) * inv;
            float t2 = (b.max[a] - ro[a]) * inv;
            if (t1 > t2) std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return false;
        }
    }
    *t = tmin;
    return tmax > 0.0f;
}

bool Editor::rayRoom(const glm::vec3& ro, const glm::vec3& rd, float* t) const {
    float best = 1e30f;
    const glm::vec3 mn = m_map.roomMin;
    const glm::vec3 mx = m_map.roomMax;
    // Six planes, accepting only hits inside the room rectangle.
    for (int axis = 0; axis < 3; axis++) {
        if (std::abs(rd[axis]) < 1e-8f) continue;
        for (int side = 0; side < 2; side++) {
            float plane = side == 0 ? mn[axis] : mx[axis];
            float t = (plane - ro[axis]) / rd[axis];
            if (t <= 0.001f || t >= best) continue;
            glm::vec3 p = ro + rd * t;
            bool inside = true;
            for (int other = 0; other < 3; other++) {
                if (other == axis) continue;
                if (p[other] < mn[other] - 0.001f || p[other] > mx[other] + 0.001f) {
                    inside = false;
                    break;
                }
            }
            if (inside) best = t;
        }
    }
    if (best < 1e29f) {
        *t = best;
        return true;
    }
    return false;
}

void Editor::pick3D(int mouseX, int mouseY) {
    if (m_lastScreenW <= 0 || m_lastScreenH <= 0) return;
    float aspect = static_cast<float>(m_lastScreenW) / static_cast<float>(m_lastScreenH);
    float fovTan = std::tan(glm::radians(Lighting::kFovDeg * 0.5f));
    float ndcX = (2.0f * static_cast<float>(mouseX) / m_lastScreenW - 1.0f) * aspect * fovTan;
    float ndcY = (1.0f - 2.0f * static_cast<float>(mouseY) / m_lastScreenH) * fovTan;
    glm::vec3 rd = glm::normalize(cameraFwd() + ndcX * cameraRight() + ndcY * cameraUp());
    glm::vec3 ro = m_camera.pos;

    int bestBrush = -1;
    float bestT = 1e30f;
    for (int i = 0; i < static_cast<int>(m_map.brushes.size()); i++) {
        float t;
        if (rayBrush(ro, rd, m_map.brushes[i], &t) && t < bestT) {
            bestT = t;
            bestBrush = i;
        }
    }

    int bestLight = -1;
    float bestLightT = 1e30f;
    for (int i = 0; i < static_cast<int>(m_map.lights.size()); i++) {
        glm::vec3 to = m_map.lights[i].position - ro;
        float t = glm::dot(to, rd);
        if (t <= 0.0f) continue;
        float dist = glm::length(to - rd * t);
        if (dist < 0.45f && t < bestLightT) {
            bestLightT = t;
            bestLight = i;
        }
    }

    if (bestLight >= 0 && bestLightT <= bestT + 0.2f) {
        selectLight(bestLight, false);
        setStatus("Selected light %d", bestLight);
    } else if (bestBrush >= 0) {
        selectBrush(bestBrush, ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift);
        setStatus("Selected brush %d", bestBrush);
    } else if (!ImGui::GetIO().KeyCtrl) {
        clearSelection();
    }
}

void Editor::placeLight3D(int mouseX, int mouseY) {
    if (m_lastScreenW <= 0 || m_lastScreenH <= 0) return;
    float aspect = static_cast<float>(m_lastScreenW) / static_cast<float>(m_lastScreenH);
    float fovTan = std::tan(glm::radians(Lighting::kFovDeg * 0.5f));
    float ndcX = (2.0f * static_cast<float>(mouseX) / m_lastScreenW - 1.0f) * aspect * fovTan;
    float ndcY = (1.0f - 2.0f * static_cast<float>(mouseY) / m_lastScreenH) * fovTan;
    glm::vec3 rd = glm::normalize(cameraFwd() + ndcX * cameraRight() + ndcY * cameraUp());
    glm::vec3 ro = m_camera.pos;

    float bestT = 1e30f;
    int bestBrush = -1;
    for (int i = 0; i < static_cast<int>(m_map.brushes.size()); i++) {
        float t;
        if (rayBrush(ro, rd, m_map.brushes[i], &t) && t < bestT) {
            bestT = t;
            bestBrush = i;
        }
    }
    float roomT;
    if (rayRoom(ro, rd, &roomT) && roomT < bestT) {
        bestT = roomT;
        bestBrush = -1;
    }
    glm::vec3 pos = ro + rd * (bestT < 1e29f ? bestT : 6.0f);
    if (bestBrush >= 0) {
        glm::vec3 c = m_map.brushes[bestBrush].center();
        glm::vec3 delta = pos - c;
        // Nudge the lamp off the selected surface toward the camera.
        pos += glm::normalize(delta) * 0.15f;
    }
    pushUndo();
    LightDef l;
    l.position = pos;
    l.color = glm::vec3(1.0f, 0.82f, 0.62f);
    l.intensity = 40.0f;
    l.radius = 0.5f;
    m_map.lights.push_back(l);
    m_selectedBrushes.clear();
    m_selectedLight = static_cast<int>(m_map.lights.size()) - 1;
    markDirty();
    setStatus("Placed point light");
}

void Editor::handle3DInput() {
    ImGuiIO& io = ImGui::GetIO();
    m_over3D = !io.WantCaptureMouse && ImGui::IsMousePosValid(&io.MousePos) &&
               io.MousePos.x >= 0.0f && io.MousePos.y >= 0.0f &&
               io.MousePos.x < static_cast<float>(m_lastScreenW) &&
               io.MousePos.y < static_cast<float>(m_lastScreenH);
    if (!m_over3D || m_mouseLook) return;

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (m_tool == Tool::CreateLight) {
            placeLight3D(static_cast<int>(io.MousePos.x), static_cast<int>(io.MousePos.y));
        } else {
            pick3D(static_cast<int>(io.MousePos.x), static_cast<int>(io.MousePos.y));
        }
    }
}

// ---------------------------------------------------------------------------
// UI drawing
// ---------------------------------------------------------------------------

void Editor::drawMenuBar() {
    if (!ImGui::BeginMainMenuBar()) return;

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New Empty Map", "Ctrl+N")) newDocument(true);
        if (ImGui::MenuItem("New Default Map")) newDocument(false);
        ImGui::Separator();
        if (ImGui::MenuItem("Open...", "Ctrl+O")) m_showOpenDialog = true;
        if (ImGui::MenuItem("Save", "Ctrl+S")) {
            if (m_mapPath.empty() || m_mapPath.find("untitled") != std::string::npos) {
                m_showSaveAsDialog = true;
            } else {
                saveDocument(m_mapPath);
            }
        }
        if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S")) {
            m_showSaveAsDialog = true;
        }
        if (ImGui::MenuItem("Reload", "Ctrl+R")) reloadDocument();
        ImGui::Separator();
        if (ImGui::MenuItem("Exit")) m_exitRequest = true;
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, !m_undoStack.empty())) undo();
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, !m_redoStack.empty())) redo();
        ImGui::Separator();
        bool sel = !m_selectedBrushes.empty() || m_selectedLight >= 0;
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, sel)) duplicateSelection();
        if (ImGui::MenuItem("Delete", "Del", false, sel)) deleteSelection();
        if (ImGui::MenuItem("Select All", "Ctrl+A")) selectAll();
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("View")) {
        ImGui::MenuItem("Grid", nullptr, &m_showGrid);
        ImGui::MenuItem("Brush Bounds", nullptr, &m_showBrushBounds);
        ImGui::MenuItem("Lights", nullptr, &m_showLights);
        ImGui::Separator();
        if (ImGui::MenuItem("Fit All Views", "F")) fitAllViews();
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Build")) {
        if (ImGui::MenuItem("Playtest", "F5")) m_playRequest = true;
        if (ImGui::MenuItem("Reload Map", "Ctrl+R")) reloadDocument();
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("Controls")) m_showAbout = true;
        ImGui::EndMenu();
    }

    // Right-aligned map status.
    std::string title = m_mapPath + (m_modified ? " *" : "");
    float tw = ImGui::CalcTextSize(title.c_str()).x;
    ImGui::SameLine(ImGui::GetWindowWidth() - tw - 12.0f);
    ImGui::TextDisabled("%s", title.c_str());

    ImGui::EndMainMenuBar();
}

void Editor::drawToolbar(float y, float width) {
    m_lastMenuHeight = ImGui::GetFrameHeight();
    float height = ImGui::GetFrameHeight() + 10.0f;
    ImGui::SetNextWindowPos(ImVec2(0.0f, y));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse;
    ImGui::Begin("##toolbar", nullptr, flags);

    auto toolButton = [&](const char* label, Tool tool) {
        bool active = m_tool == tool;
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.52f, 0.10f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.82f, 0.62f, 0.16f, 1.0f));
        }
        if (ImGui::Button(label)) m_tool = tool;
        if (active) ImGui::PopStyleColor(2);
    };

    toolButton("Select (1)", Tool::Select);
    ImGui::SameLine();
    toolButton("Brush (2)", Tool::CreateBrush);
    ImGui::SameLine();
    toolButton("Light (3)", Tool::CreateLight);

    ImGui::SameLine();
    ImGui::TextUnformatted("|");
    ImGui::SameLine();
    ImGui::TextUnformatted("Snap");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(72.0f);
    ImGui::Combo("##snap", &m_snapIndex, kSnapNames, 6);

    ImGui::SameLine();
    ImGui::TextUnformatted("Height");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(64.0f);
    ImGui::DragFloat("##height", &m_newBrushHeight, 0.1f, 0.1f, 50.0f, "%.2f");

    ImGui::SameLine();
    ImGui::TextUnformatted("Material");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130.0f);
    ImGui::Combo("##newmat", &m_newBrushMaterial, kMaterialNames, kNumMaterials);

    ImGui::SameLine();
    ImGui::TextUnformatted("|");
    ImGui::SameLine();
    ImGui::BeginDisabled(m_undoStack.empty());
    if (ImGui::Button("Undo")) undo();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(m_redoStack.empty());
    if (ImGui::Button("Redo")) redo();
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::Button("Save")) {
        if (m_mapPath.empty() || m_mapPath.find("untitled") != std::string::npos) {
            m_showSaveAsDialog = true;
        } else {
            saveDocument(m_mapPath);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Playtest (F5)")) m_playRequest = true;

    m_lastToolbarHeight = ImGui::GetWindowHeight();
    ImGui::End();
}

void Editor::drawOutliner(float x, float y, float w, float h) {
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(w, h));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("World", nullptr, flags);

    ImGui::TextDisabled("Room");
    ImGui::Text("min %.1f %.1f %.1f", m_map.roomMin.x, m_map.roomMin.y, m_map.roomMin.z);
    ImGui::Text("max %.1f %.1f %.1f", m_map.roomMax.x, m_map.roomMax.y, m_map.roomMax.z);

    ImGui::SeparatorText("Brushes");
    ImGui::BeginChild("##brushes", ImVec2(0, ImGui::GetContentRegionAvail().y * 0.55f), true);
    for (int i = 0; i < static_cast<int>(m_map.brushes.size()); i++) {
        const Brush& b = m_map.brushes[i];
        bool selected = std::find(m_selectedBrushes.begin(), m_selectedBrushes.end(), i)
                        != m_selectedBrushes.end();
        ImGui::PushID(i);
        glm::vec4 mc = materialColor(b.faceMaterials[0]);
        ImGui::ColorButton("##swatch", ImVec4(mc.r, mc.g, mc.b, 1.0f),
                           ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop,
                           ImVec2(12, 12));
        ImGui::SameLine();
        char label[160];
        glm::vec3 c = b.center();
        std::snprintf(label, sizeof(label), "Brush %d  %s  (%.1f, %.1f, %.1f)",
                      i, materialName(b.faceMaterials[0]), c.x, c.y, c.z);
        if (ImGui::Selectable(label, selected, ImGuiSelectableFlags_AllowDoubleClick)) {
            selectBrush(i, ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift);
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                glm::vec3 target = b.center();
                glm::vec3 dir = glm::normalize(target - m_camera.pos);
                m_camera.yaw = std::atan2(dir.x, dir.z);
                m_camera.pitch = std::asin(glm::clamp(dir.y, -1.0f, 1.0f));
            }
        }
        ImGui::PopID();
    }
    if (m_map.brushes.empty()) ImGui::TextDisabled("No brushes");
    ImGui::EndChild();

    ImGui::SeparatorText("Lights");
    ImGui::BeginChild("##lights", ImVec2(0, ImGui::GetContentRegionAvail().y * 0.6f), true);
    for (int i = 0; i < static_cast<int>(m_map.lights.size()); i++) {
        const LightDef& l = m_map.lights[i];
        bool selected = m_selectedLight == i;
        ImGui::PushID(1000 + i);
        ImGui::ColorButton("##lswatch", ImVec4(l.color.r, l.color.g, l.color.b, 1.0f),
                           ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop,
                           ImVec2(12, 12));
        ImGui::SameLine();
        const char* type = l.type == LightType::Point ? "Point" :
                           l.type == LightType::Spot ? "Spot" : "Sun";
        char label[160];
        std::snprintf(label, sizeof(label), "Light %d  %s  %.0f", i, type, l.intensity);
        if (ImGui::Selectable(label, selected)) {
            selectLight(i, false);
        }
        ImGui::PopID();
    }
    if (m_map.lights.empty()) ImGui::TextDisabled("No lights");
    ImGui::EndChild();

    if (!m_map.quads.empty()) {
        ImGui::SeparatorText("Quads");
        ImGui::TextDisabled("%d emissive/trim quads", static_cast<int>(m_map.quads.size()));
    }

    ImGui::Separator();
    if (ImGui::Button("Add Brush")) m_tool = Tool::CreateBrush;
    ImGui::SameLine();
    if (ImGui::Button("Add Light")) m_tool = Tool::CreateLight;
    ImGui::SameLine();
    ImGui::BeginDisabled(m_selectedBrushes.empty() && m_selectedLight < 0);
    if (ImGui::Button("Delete")) deleteSelection();
    ImGui::EndDisabled();

    ImGui::End();
}

void Editor::drawMaterialPalette() {
    ImGui::SeparatorText("Material Palette");
    int target = -1;
    if (!m_selectedBrushes.empty()) {
        if (m_faceSelection >= 0) target = primaryBrush().faceMaterials[m_faceSelection];
        else target = primaryBrush().faceMaterials[0];
    } else {
        target = m_newBrushMaterial;
    }

    const int columns = 6;
    for (int i = 0; i < kNumMaterials; i++) {
        ImGui::PushID(i);
        ImTextureID tex = static_cast<ImTextureID>(m_materialPreviews[i]);
        if (ImGui::ImageButton("##mat", tex, ImVec2(40, 40))) {
            if (m_selectedBrushes.empty()) {
                m_newBrushMaterial = i;
                setStatus("New brush material: %s", kMaterialNames[i]);
            } else {
                pushUndo();
                for (int idx : m_selectedBrushes) {
                    if (m_faceSelection >= 0) {
                        m_map.brushes[idx].faceMaterials[m_faceSelection] = i;
                    } else {
                        m_map.brushes[idx].setMaterial(i);
                    }
                }
                markDirty();
                setStatus("Material: %s", kMaterialNames[i]);
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", kMaterialNames[i]);
        }
        if (i == target) {
            ImVec2 p = ImGui::GetItemRectMin();
            ImVec2 q = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddRect(p, q, IM_COL32(255, 210, 50, 255), 0.0f, 0, 2.0f);
        }
        ImGui::PopID();
        if ((i + 1) % columns != 0) ImGui::SameLine();
    }

    if (!m_selectedBrushes.empty()) {
        ImGui::Spacing();
        ImGui::Text("Target: %s",
                    m_faceSelection >= 0 ? kFaceNames[m_faceSelection] : "all faces");
        if (m_faceSelection >= 0 && ImGui::Button("Apply target to all faces")) {
            m_faceSelection = -1;
        }
    } else {
        ImGui::Spacing();
        ImGui::TextDisabled("Select a brush to assign materials.");
    }
}

void Editor::drawInspector(float x, float y, float w, float h) {
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(w, h));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("Properties", nullptr, flags);

    if (!m_selectedBrushes.empty()) {
        Brush& b = primaryBrush();
        ImGui::Text("Brush %d", m_selectedBrushes.front());
        if (m_selectedBrushes.size() > 1) {
            ImGui::SameLine();
            ImGui::TextDisabled("(+%d selected)", static_cast<int>(m_selectedBrushes.size()) - 1);
        }

        glm::vec3 center = b.center();
        bool changed = ImGui::DragFloat3("Position", &center.x, 0.05f,
                                         -500.0f, 500.0f, "%.3f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            glm::vec3 delta = center - b.center();
            for (int idx : m_selectedBrushes) {
                m_map.brushes[idx].min += delta;
                m_map.brushes[idx].max += delta;
            }
            markDirty();
        }

        glm::vec3 size = b.size();
        changed = ImGui::DragFloat3("Size", &size.x, 0.05f,
                                    kMinBrushSize, 200.0f, "%.3f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            glm::vec3 c = b.center();
            b.min = c - size * 0.5f;
            b.max = c + size * 0.5f;
            markDirty();
        }

        ImGui::SeparatorText("Face Materials");
        for (int f = 0; f < 6; f++) {
            ImGui::PushID(f);
            ImGui::Text("%s", kFaceNames[f]);
            ImGui::SameLine(80.0f);
            ImGui::SetNextItemWidth(-1.0f);
            int mat = b.faceMaterials[f];
            changed = ImGui::Combo("##facemat", &mat, kMaterialNames, kNumMaterials);
            if (ImGui::IsItemActivated()) {
                m_faceSelection = f;
                pushUndo();
            }
            if (changed) {
                b.faceMaterials[f] = mat;
                m_faceSelection = f;
                markDirty();
            }
            ImGui::PopID();
        }

        ImGui::SeparatorText("Surface");
        float uvU = b.uvScaleU;
        changed = ImGui::DragFloat("UV Scale U", &uvU, 0.02f, 0.05f, 100.0f, "%.2f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            b.uvScaleU = uvU;
            markDirty();
        }
        float uvV = b.uvScaleV;
        changed = ImGui::DragFloat("UV Scale V", &uvV, 0.02f, 0.05f, 100.0f, "%.2f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            b.uvScaleV = uvV;
            markDirty();
        }
        float rough = b.roughness;
        changed = ImGui::SliderFloat("Roughness", &rough, 0.0f, 1.0f);
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            b.roughness = rough;
            markDirty();
        }
        bool solid = b.solid;
        if (ImGui::Checkbox("Solid (collision)", &solid)) {
            pushUndo();
            b.solid = solid;
            markDirty();
        }
        ImGui::Checkbox("Show all brush bounds", &m_showBrushBounds);

        ImGui::Spacing();
        if (ImGui::Button("Duplicate")) duplicateSelection();
        ImGui::SameLine();
        if (ImGui::Button("Delete")) deleteSelection();

        drawMaterialPalette();
    } else if (m_selectedLight >= 0) {
        LightDef& l = m_map.lights[m_selectedLight];
        ImGui::Text("Light %d", m_selectedLight);

        int type = static_cast<int>(l.type);
        const char* types[] = {"Point", "Spot", "Sun"};
        if (ImGui::Combo("Type", &type, types, 3)) {
            pushUndo();
            l.type = static_cast<LightType>(type);
            markDirty();
        }

        glm::vec3 pos = l.position;
        bool changed = ImGui::DragFloat3("Position", &pos.x, 0.05f,
                                         -500.0f, 500.0f, "%.3f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            l.position = pos;
            markDirty();
        }

        if (l.type != LightType::Point) {
            glm::vec3 dir = l.direction;
            changed = ImGui::DragFloat3("Direction", &dir.x, 0.02f, -1.0f, 1.0f, "%.3f");
            if (ImGui::IsItemActivated()) pushUndo();
            if (changed) {
                if (glm::length(dir) > 1e-5f) l.direction = glm::normalize(dir);
                markDirty();
            }
        }

        glm::vec3 col = l.color;
        changed = ImGui::ColorEdit3("Color", &col.x);
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            l.color = col;
            markDirty();
        }

        float intensity = l.intensity;
        changed = ImGui::DragFloat("Intensity", &intensity, 0.5f,
                                   0.0f, 10000.0f, "%.1f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            l.intensity = intensity;
            markDirty();
        }

        if (l.type != LightType::Sun) {
            float radius = l.radius;
            changed = ImGui::DragFloat("Radius", &radius, 0.01f, 0.0f, 20.0f, "%.2f");
            if (ImGui::IsItemActivated()) pushUndo();
            if (changed) {
                l.radius = radius;
                markDirty();
            }
            float range = l.range;
            changed = ImGui::DragFloat("Range (0 = inf)", &range, 0.1f,
                                       0.0f, 500.0f, "%.1f");
            if (ImGui::IsItemActivated()) pushUndo();
            if (changed) {
                l.range = range;
                markDirty();
            }
        }

        if (l.type == LightType::Spot) {
            float inner = l.innerConeDeg;
            float outer = l.outerConeDeg;
            changed = ImGui::SliderFloat("Inner Cone", &inner, 0.0f, 89.0f, "%.1f deg");
            if (ImGui::IsItemActivated()) pushUndo();
            if (changed) {
                l.innerConeDeg = std::min(inner, l.outerConeDeg);
                markDirty();
            }
            changed = ImGui::SliderFloat("Outer Cone", &outer, 1.0f, 89.0f, "%.1f deg");
            if (ImGui::IsItemActivated()) pushUndo();
            if (changed) {
                l.outerConeDeg = std::max(outer, l.innerConeDeg);
                markDirty();
            }
        }

        float softness = l.softness;
        changed = ImGui::SliderFloat("Shadow Softness", &softness, 0.1f, 8.0f, "%.2f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            l.softness = softness;
            markDirty();
        }

        bool shadow = l.castsShadow;
        if (ImGui::Checkbox("Casts Shadow", &shadow)) {
            pushUndo();
            l.castsShadow = shadow;
            markDirty();
        }
        bool flicker = l.flicker;
        if (ImGui::Checkbox("Flicker", &flicker)) {
            pushUndo();
            l.flicker = flicker;
            markDirty();
        }
        bool enabled = l.enabled;
        if (ImGui::Checkbox("Enabled", &enabled)) {
            pushUndo();
            l.enabled = enabled;
            markDirty();
        }

        ImGui::Spacing();
        if (ImGui::Button("Duplicate")) duplicateSelection();
        ImGui::SameLine();
        if (ImGui::Button("Delete")) deleteSelection();
    } else {
        ImGui::TextDisabled("No selection");
        ImGui::SeparatorText("Room");
        glm::vec3 roomMin = m_map.roomMin;
        glm::vec3 roomMax = m_map.roomMax;
        bool changed = ImGui::DragFloat3("Room Min", &roomMin.x, 0.1f,
                                         -1000.0f, 1000.0f, "%.2f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed && roomMin.x < roomMax.x && roomMin.y < roomMax.y &&
            roomMin.z < roomMax.z) {
            m_map.roomMin = roomMin;
            markDirty();
        }
        changed = ImGui::DragFloat3("Room Max", &roomMax.x, 0.1f,
                                    -1000.0f, 1000.0f, "%.2f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed && roomMin.x < roomMax.x && roomMin.y < roomMax.y &&
            roomMin.z < roomMax.z) {
            m_map.roomMax = roomMax;
            markDirty();
        }

        ImGui::SeparatorText("Environment");
        glm::vec3 amb = m_map.env.ambientColor;
        changed = ImGui::ColorEdit3("Ambient", &amb.x);
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            m_map.env.ambientColor = amb;
            markDirty();
        }
        float ambientIntensity = m_map.env.ambientIntensity;
        changed = ImGui::SliderFloat("Ambient Intensity", &ambientIntensity,
                                     0.0f, 2.0f, "%.3f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            m_map.env.ambientIntensity = ambientIntensity;
            markDirty();
        }
        glm::vec3 fog = m_map.env.fogColor;
        changed = ImGui::ColorEdit3("Fog", &fog.x);
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            m_map.env.fogColor = fog;
            markDirty();
        }
        float fogDensity = m_map.env.fogDensity;
        changed = ImGui::DragFloat("Fog Density", &fogDensity,
                                   0.0005f, 0.0f, 1.0f, "%.4f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            m_map.env.fogDensity = fogDensity;
            markDirty();
        }
        float exposure = m_map.env.exposure;
        changed = ImGui::DragFloat("Exposure", &exposure, 0.01f, 0.01f, 10.0f, "%.2f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            m_map.env.exposure = exposure;
            markDirty();
        }
        float bloom = m_map.env.bloomStrength;
        changed = ImGui::SliderFloat("Bloom", &bloom, 0.0f, 2.0f, "%.2f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            m_map.env.bloomStrength = bloom;
            markDirty();
        }
        float bloomThreshold = m_map.env.bloomThreshold;
        changed = ImGui::DragFloat("Bloom Threshold", &bloomThreshold,
                                   0.02f, 0.0f, 20.0f, "%.2f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            m_map.env.bloomThreshold = bloomThreshold;
            markDirty();
        }

        ImGui::SeparatorText("Player Spawn");
        glm::vec3 spawn = m_map.playerSpawn;
        changed = ImGui::DragFloat3("Spawn", &spawn.x, 0.05f,
                                    -500.0f, 500.0f, "%.2f");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            m_map.playerSpawn = spawn;
            markDirty();
        }
        float yaw = m_map.playerYaw;
        changed = ImGui::DragFloat("Spawn Yaw", &yaw, 1.0f, -180.0f, 180.0f, "%.1f deg");
        if (ImGui::IsItemActivated()) pushUndo();
        if (changed) {
            m_map.playerYaw = yaw;
            markDirty();
        }
        if (ImGui::Button("Set Spawn To Camera")) setSpawnToCamera();

        ImGui::SeparatorText("Stats");
        ImGui::Text("%d brushes", static_cast<int>(m_map.brushes.size()));
        ImGui::Text("%d lights", static_cast<int>(m_map.lights.size()));
        ImGui::Text("%d quads", static_cast<int>(m_map.quads.size()));
    }

    ImGui::End();
}

void Editor::drawOrthoWindow(float x, float y, float w, float h) {
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(w, h));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("Construction Views", nullptr, flags);

    ImVec2 avail = ImGui::GetContentRegionAvail();
    float gap = ImGui::GetStyle().ItemSpacing.y;
    float topH = std::max(80.0f, (avail.y - gap) * 0.55f);
    float bottomH = std::max(60.0f, avail.y - topH - gap * 2.0f);

    drawOrthoPane(AxisView::Top, "Top (X / Z)", ImVec2(avail.x, topH));
    ImGui::Spacing();

    float halfW = std::max(80.0f, (avail.x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);
    drawOrthoPane(AxisView::Front, "Front (X / Y)", ImVec2(halfW, bottomH));
    ImGui::SameLine();
    drawOrthoPane(AxisView::Side, "Side (Z / Y)", ImVec2(halfW, bottomH));

    ImGui::End();
}

void Editor::drawStatusBar(float y, float width) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, y));
    ImGui::SetNextWindowSize(ImVec2(width, 26.0f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse;
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.04f, 0.05f, 0.07f, 0.92f));
    ImGui::Begin("##status", nullptr, flags);

    const char* tool = m_tool == Tool::Select ? "Select" :
                       m_tool == Tool::CreateBrush ? "Brush" : "Light";
    ImGui::Text("EDITOR | %s | snap %.3g | %d brushes | %d lights | %.0f FPS",
                tool, snapValue(), static_cast<int>(m_map.brushes.size()),
                static_cast<int>(m_map.lights.size()), ImGui::GetIO().Framerate);
    ImGui::SameLine();
    if (m_statusTimer > 0.0f && !m_status.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.3f, 1.0f), "  %s", m_status.c_str());
    } else {
        ImGui::TextDisabled("  RMB look/walk  |  MMB/RMB pan views  |  Wheel zoom  |  F fit  |  Tab play");
    }

    ImGui::End();
    ImGui::PopStyleColor();
}

void Editor::drawModals() {
    if (m_showOpenDialog) {
        ImGui::OpenPopup("Open Map");
        m_showOpenDialog = false;
        m_scanMaps = true;
    }
    if (m_showSaveAsDialog) {
        ImGui::OpenPopup("Save Map As");
        m_showSaveAsDialog = false;
        std::snprintf(m_pathBuffer, sizeof(m_pathBuffer), "%s", m_mapPath.c_str());
    }
    if (m_showAbout) {
        ImGui::OpenPopup("About / Controls");
        m_showAbout = false;
    }

    if (m_scanMaps) {
        m_scanMaps = false;
        m_mapFiles.clear();
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator("maps", ec)) {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            if (ext == ".rtmap") {
                m_mapFiles.push_back(entry.path().string());
            }
        }
        std::sort(m_mapFiles.begin(), m_mapFiles.end());
        m_selectedFile = -1;
    }

    ImGui::SetNextWindowSize(ImVec2(600, 440), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Open Map", nullptr, ImGuiWindowFlags_NoResize)) {
        ImGui::TextUnformatted("Path");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-90.0f);
        ImGui::InputText("##openpath", m_pathBuffer, sizeof(m_pathBuffer));
        ImGui::SameLine();
        if (ImGui::Button("Load")) {
            loadDocument(m_pathBuffer);
            ImGui::CloseCurrentPopup();
        }

        ImGui::Separator();
        ImGui::BeginChild("##files", ImVec2(0, 300), true);
        for (int i = 0; i < static_cast<int>(m_mapFiles.size()); i++) {
            bool sel = m_selectedFile == i;
            if (ImGui::Selectable(m_mapFiles[i].c_str(), sel,
                                  ImGuiSelectableFlags_AllowDoubleClick)) {
                m_selectedFile = i;
                std::snprintf(m_pathBuffer, sizeof(m_pathBuffer), "%s",
                              m_mapFiles[i].c_str());
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    loadDocument(m_mapFiles[i]);
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        if (m_mapFiles.empty()) {
            ImGui::TextDisabled("No .rtmap files found in maps/.");
        }
        ImGui::EndChild();

        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowSize(ImVec2(520, 170), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Save Map As", nullptr, ImGuiWindowFlags_NoResize)) {
        ImGui::TextUnformatted("Save to:");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##savepath", m_pathBuffer, sizeof(m_pathBuffer));
        ImGui::Spacing();
        if (ImGui::Button("Save")) {
            saveDocument(m_pathBuffer);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowSize(ImVec2(620, 400), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("About / Controls", nullptr, ImGuiWindowFlags_NoResize)) {
        ImGui::TextUnformatted("ProceduralRT Level Editor");
        ImGui::Separator();
        ImGui::BulletText("1 / 2 / 3: Select, Brush, Light tools");
        ImGui::BulletText("LMB in a view: select, move or drag corner handles");
        ImGui::BulletText("LMB drag with Brush tool: create a brush");
        ImGui::BulletText("RMB / MMB in an ortho view: pan; wheel: zoom");
        ImGui::BulletText("RMB in the 3D view: mouse look; WASD fly; Space/C up/down");
        ImGui::BulletText("Ctrl+Z / Ctrl+Y: undo / redo; Ctrl+D: duplicate; Del: delete");
        ImGui::BulletText("Ctrl+S: save; Ctrl+O: open; Ctrl+R: reload; F: fit views");
        ImGui::BulletText("Tab: playtest / edit; F5: playtest from spawn");
        ImGui::Separator();
        ImGui::TextDisabled("Map format: .rtmap v2 (ASCII, brushes + quads + lights + environment)");
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Editor::drawUI(int screenW, int screenH, bool mouseLook) {
    if (!m_active || !m_initialized) return;
    m_lastScreenW = screenW;
    m_lastScreenH = screenH;
    m_mouseLook = mouseLook;

    drawMenuBar();

    float menuH = ImGui::GetFrameHeight();
    drawToolbar(menuH, static_cast<float>(screenW));
    float top = menuH + m_lastToolbarHeight;
    float statusH = 26.0f;
    float bottom = static_cast<float>(screenH) - statusH;

    float leftW = 285.0f;
    float rightW = 345.0f;
    drawOutliner(0.0f, top, leftW, bottom - top);
    drawInspector(static_cast<float>(screenW) - rightW, top, rightW, bottom - top);

    float centerW = static_cast<float>(screenW) - leftW - rightW;
    if (centerW > 120.0f) {
        float orthoW = std::min(centerW * 0.54f, 560.0f);
        drawOrthoWindow(leftW, top, orthoW, std::max(140.0f, (bottom - top) * 0.58f));
    }

    drawStatusBar(bottom, static_cast<float>(screenW));
    drawModals();
    handle3DInput();
}

// ---------------------------------------------------------------------------
// 3D overlay
// ---------------------------------------------------------------------------

void Editor::addLine(std::vector<LineVertex>& out, const glm::vec3& a,
                     const glm::vec3& b, const glm::vec4& color) {
    out.push_back({a, color});
    out.push_back({b, color});
}

void Editor::addBoxLines(std::vector<LineVertex>& out, const glm::vec3& mn,
                         const glm::vec3& mx, const glm::vec4& color) {
    glm::vec3 p[8] = {
        {mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z},
        {mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mn.x, mx.y, mx.z}, {mx.x, mx.y, mx.z},
    };
    static const int edges[12][2] = {
        {0, 1}, {2, 3}, {4, 5}, {6, 7},
        {0, 2}, {1, 3}, {4, 6}, {5, 7},
        {0, 4}, {1, 5}, {2, 6}, {3, 7},
    };
    for (const auto& e : edges) addLine(out, p[e[0]], p[e[1]], color);
}

void Editor::addCrossLines(std::vector<LineVertex>& out, const glm::vec3& p,
                           float size, const glm::vec4& color) {
    addLine(out, p - glm::vec3(size, 0, 0), p + glm::vec3(size, 0, 0), color);
    addLine(out, p - glm::vec3(0, size, 0), p + glm::vec3(0, size, 0), color);
    addLine(out, p - glm::vec3(0, 0, size), p + glm::vec3(0, 0, size), color);
}

void Editor::appendLines(std::vector<LineVertex>& out) {
    out.clear();

    if (m_showGrid) {
        float y = m_map.roomMin.y + 0.006f;
        for (float x = std::floor(m_map.roomMin.x); x <= m_map.roomMax.x; x += 1.0f) {
            bool major = std::abs(std::fmod(x, 5.0f)) < 0.01f;
            addLine(out, glm::vec3(x, y, m_map.roomMin.z),
                    glm::vec3(x, y, m_map.roomMax.z),
                    major ? kGridMajor : kGridMinor);
        }
        for (float z = std::floor(m_map.roomMin.z); z <= m_map.roomMax.z; z += 1.0f) {
            bool major = std::abs(std::fmod(z, 5.0f)) < 0.01f;
            addLine(out, glm::vec3(m_map.roomMin.x, y, z),
                    glm::vec3(m_map.roomMax.x, y, z),
                    major ? kGridMajor : kGridMinor);
        }
    }

    addBoxLines(out, m_map.roomMin, m_map.roomMax, kRoomLine);

    for (int i = 0; i < static_cast<int>(m_map.brushes.size()); i++) {
        bool selected = std::find(m_selectedBrushes.begin(), m_selectedBrushes.end(), i)
                        != m_selectedBrushes.end();
        if (!selected && !m_showBrushBounds) continue;
        const Brush& b = m_map.brushes[i];
        glm::vec4 c = selected ? kSelection
                               : glm::vec4(glm::vec3(materialColor(b.faceMaterials[0])), 0.35f);
        addBoxLines(out, b.min, b.max, c);
    }

    if (m_showLights) {
        for (int i = 0; i < static_cast<int>(m_map.lights.size()); i++) {
            const LightDef& l = m_map.lights[i];
            glm::vec4 c(l.color.r, l.color.g, l.color.b, 1.0f);
            float s = (m_selectedLight == i) ? 0.45f : 0.28f;
            addCrossLines(out, l.position, s, c);
            if (l.type == LightType::Spot) {
                glm::vec3 dir = glm::normalize(l.direction);
                glm::vec3 up = std::abs(dir.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
                glm::vec3 right = glm::normalize(glm::cross(dir, up));
                glm::vec3 realUp = glm::cross(right, dir);
                float tanOuter = std::tan(glm::radians(l.outerConeDeg));
                for (int k = 0; k < 4; k++) {
                    float ang = k * glm::pi<float>() * 0.5f;
                    glm::vec3 d = glm::normalize(dir + (right * std::cos(ang) +
                                                       realUp * std::sin(ang)) * tanOuter);
                    addLine(out, l.position, l.position + d * 2.0f, c);
                }
            } else if (l.type == LightType::Sun) {
                glm::vec3 dir = glm::normalize(l.direction);
                addLine(out, l.position, l.position + dir * 1.5f, c);
            }
        }
    }

    if (glm::length(m_camera.pos - (m_map.playerSpawn + glm::vec3(0, 1.0f, 0))) > 2.2f) {
        glm::vec4 c = kSpawnColor;
        addBoxLines(out, m_map.playerSpawn - glm::vec3(0.25f, 0.0f, 0.25f),
                    m_map.playerSpawn + glm::vec3(0.25f, 1.7f, 0.25f), c);
        float yaw = glm::radians(m_map.playerYaw);
        glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw));
        addLine(out, m_map.playerSpawn + glm::vec3(0, 0.8f, 0),
                m_map.playerSpawn + glm::vec3(0, 0.8f, 0) + fwd * 1.2f, c);
    }
}

void Editor::drawLineBatch(const std::vector<LineVertex>& lines,
                           const glm::mat4& viewProj, const glm::vec3& camPos,
                           GLuint depthTex, int screenW, int screenH) {
    if (lines.empty()) return;

    glUseProgram(m_lineProgram);
    glUniformMatrix4fv(m_lineViewProj, 1, GL_FALSE, &viewProj[0][0]);
    glUniform3fv(m_lineCamPos, 1, &camPos[0]);
    glUniform2f(m_lineResolution, static_cast<float>(screenW), static_cast<float>(screenH));
    glUniform1i(m_lineUseDepth, depthTex ? 1 : 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, depthTex);
    glUniform1i(m_lineDepth, 0);

    glBindVertexArray(m_lineVao);
    glBindBuffer(GL_ARRAY_BUFFER, m_lineVbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(lines.size() * sizeof(LineVertex)),
                 lines.data(), GL_DYNAMIC_DRAW);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glLineWidth(1.0f);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lines.size()));
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    glUseProgram(0);
}

void Editor::drawOverlay(const glm::vec3& camPos, const glm::vec3& camFwd,
                         const glm::vec3& camRight, const glm::vec3& camUp,
                         float fovTan, float aspect, GLuint depthTex,
                         int screenW, int screenH) {
    if (!m_active || !m_initialized) return;
    (void)camRight;

    appendLines(m_lineScratch);
    if (m_lineScratch.empty()) return;

    float fovY = 2.0f * std::atan(fovTan);
    glm::mat4 proj = glm::perspective(fovY, aspect, 0.05f, 1000.0f);
    glm::mat4 view = glm::lookAt(camPos, camPos + camFwd, camUp);
    glm::mat4 viewProj = proj * view;
    drawLineBatch(m_lineScratch, viewProj, camPos, depthTex, screenW, screenH);
}
