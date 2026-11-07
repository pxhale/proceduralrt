#pragma once

#include <GL/glew.h>
#include <glm/glm.hpp>
#include "Scene.h"
#include "Lighting.h"

// Must match the GLSL `Plane` struct (std430): 4x vec4 + 4 scalars + vec4 = 96 bytes.
struct GPUPlane {
    glm::vec4 p;
    glm::vec4 e1;
    glm::vec4 e2;
    glm::vec4 n;
    int matId;
    float uvScaleU;
    float uvScaleV;
    float roughness;
    glm::vec4 emissive;
};

// Must match the GLSL `Light` struct (std430): 5x vec4 = 80 bytes.
struct GPULight {
    glm::vec4 posType;       // xyz = position, w = type (0 point, 1 spot, 2 sun)
    glm::vec4 dirRange;      // xyz = direction, w = range (0 = unbounded)
    glm::vec4 colorIntensity; // rgb = color, a = intensity
    glm::vec4 cone;          // x = source radius, y = cos(inner), z = cos(outer),
                             // w = shadow softness
    glm::vec4 flags;         // x = casts shadow, y = flicker, z = enabled
};

// Per-material parameters, indexed by material id (std430 in the shader).
struct GPUMaterial {
    glm::vec4 tint;    // rgb albedo tint, a = specular strength
    glm::vec4 params;  // x = normal strength, y = roughness,
                       // z = macro variation, w = procedural detail mix
};

static_assert(sizeof(GPUPlane) == 96, "GPUPlane layout must match the GLSL Plane struct");
static_assert(sizeof(GPULight) == 80, "GPULight layout must match the GLSL Light struct");
static_assert(sizeof(GPUMaterial) == 32, "GPUMaterial layout must match the GLSL Material struct");

class Renderer {
public:
    Renderer();
    ~Renderer();

    bool init(int width, int height);
    void shutdown();
    void resize(int width, int height);
    void render(const glm::vec3& camPos, const glm::vec3& camFwd,
                const glm::vec3& camRight, const glm::vec3& camUp,
                float fovTan, float aspect,
                bool flashOn, const glm::vec3& flashPos,
                const glm::vec3& flashDir, float flashConeDeg,
                float time);
    void loadScene(const Level& level);

    // Tunables (also editable per map through MapData::env)
    void setExposure(float exposure) { m_env.exposure = exposure; }
    float exposure() const { return m_env.exposure; }
    void setAmbient(float intensity, const glm::vec3& color) {
        m_env.ambientIntensity = intensity;
        m_env.ambientColor = color;
    }
    void setFlashlight(const glm::vec3& color, float intensity) {
        m_flashColor = color;
        m_flashIntensity = intensity;
    }

    GLuint depthTexture() const { return m_depthTex; }
    int width() const { return m_width; }
    int height() const { return m_height; }

private:
    GLuint compileShader(GLenum type, const char* src);
    GLuint linkProgram(GLuint vs, GLuint fs);
    GLuint linkComputeProgram(const char* src);
    bool checkGlError(const char* context);
    void generateTextures();
    void uploadMaterialTable();
    void allocateOutput();

    int m_width = 1280;
    int m_height = 720;
    int m_texSize = 512;

    // Lighting tunables
    Environment m_env;
    glm::vec3 m_flashColor = Lighting::kDefaultFlashlightColor;
    float m_flashIntensity = Lighting::kDefaultFlashlightIntensity;

    // Compute shader
    GLuint m_computeProgram = 0;

    // Fullscreen/post pass
    GLuint m_fsQuadProgram = 0;
    GLuint m_vao = 0;

    // HDR scene target + linear depth for the editor overlay
    GLuint m_outputTex = 0;
    GLuint m_depthTex = 0;

    // Texture array
    GLuint m_texArray = 0;

    // Scene buffers
    GLuint m_planeSSBO = 0;
    GLuint m_lightSSBO = 0;
    GLuint m_matSSBO = 0;
    int m_numPlanes = 0;
    int m_numLights = 0;

    // Cached compute uniforms
    GLint m_uCamPos = -1;
    GLint m_uCamFwd = -1;
    GLint m_uCamRight = -1;
    GLint m_uCamUp = -1;
    GLint m_uFovTan = -1;
    GLint m_uAspect = -1;
    GLint m_uResolution = -1;
    GLint m_uTexSize = -1;
    GLint m_uNumPlanes = -1;
    GLint m_uNumLights = -1;
    GLint m_uAmbientIntensity = -1;
    GLint m_uAmbientColor = -1;
    GLint m_uFogColor = -1;
    GLint m_uFogDensity = -1;
    GLint m_uTime = -1;
    GLint m_uFlashOn = -1;
    GLint m_uFlashPos = -1;
    GLint m_uFlashDir = -1;
    GLint m_uFlashConeCosInner = -1;
    GLint m_uFlashConeCosOuter = -1;
    GLint m_uFlashColor = -1;
    GLint m_uFlashIntensity = -1;

    // Cached post uniforms
    GLint m_fsScreenTex = -1;
    GLint m_fsResolution = -1;
    GLint m_uExposure = -1;
    GLint m_uBloomStrength = -1;
    GLint m_uBloomThreshold = -1;
};
