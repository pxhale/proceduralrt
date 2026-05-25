#pragma once

#include <GL/glew.h>
#include <glm/glm.hpp>
#include "Scene.h"
#include "PerlinNoise.h"

struct GPUPlane {
    glm::vec4 p;
    glm::vec4 e1;
    glm::vec4 e2;
    glm::vec4 n;
    int matId;
    float uvScaleU;
    float uvScaleV;
    float padding;
};

struct GPULight {
    glm::vec4 pos;
    glm::vec4 col;
};

class Renderer {
public:
    Renderer();
    ~Renderer();

    bool init(int width, int height);
    void resize(int width, int height);
    void render(const glm::vec3& camPos, const glm::vec3& camFwd,
                const glm::vec3& camRight, const glm::vec3& camUp,
                float fovTan, float aspect,
                bool flashOn, const glm::vec3& flashPos,
                const glm::vec3& flashDir, float flashConeDeg,
                float time);
    void loadScene(const Level& level);

private:
    GLuint compileShader(GLenum type, const char* src);
    GLuint linkProgram(GLuint vs, GLuint fs);
    GLuint linkComputeProgram(const char* src);
    bool checkGlError(const char* context);
    void generateTextures();

    int m_width = 1280;
    int m_height = 720;

    // Compute shader
    GLuint m_computeProgram = 0;

    // Fullscreen pass
    GLuint m_fsQuadProgram = 0;
    GLuint m_vao = 0;

    // Output texture
    GLuint m_outputTex = 0;

    // Texture array
    GLuint m_texArray = 0;

    // Scene buffers
    GLuint m_planeSSBO = 0;
    GLuint m_lightSSBO = 0;
    int m_numPlanes = 0;
    int m_numLights = 0;

    // Cached uniforms
    GLint m_uCamPos = -1;
    GLint m_uCamFwd = -1;
    GLint m_uCamRight = -1;
    GLint m_uCamUp = -1;
    GLint m_uFovTan = -1;
    GLint m_uAspect = -1;
    GLint m_uNumPlanes = -1;
    GLint m_uNumLights = -1;
    GLint m_uAmbientIntensity = -1;
    GLint m_uAmbientColor = -1;
    GLint m_uTime = -1;
    GLint m_uFlashOn = -1;
    GLint m_uFlashPos = -1;
    GLint m_uFlashDir = -1;
    GLint m_uFlashConeCos = -1;
    GLint m_uFlashColor = -1;
    GLint m_uFlashIntensity = -1;
};
