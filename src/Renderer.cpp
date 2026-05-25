#include "Renderer.h"
#include <cstdio>
#include <vector>
#include <cmath>

static const char* g_computeSrc = R"glsl(
#version 450 core

layout(local_size_x = 16, local_size_y = 16) in;

struct Plane {
    vec4 p;
    vec4 e1;
    vec4 e2;
    vec4 n;
    int matId;
    float uvScaleU;
    float uvScaleV;
    float pad;
};

struct Light {
    vec4 pos;
    vec4 col;
};

layout(std430, binding = 0) readonly buffer Geometry {
    Plane planes[];
} geo;

layout(std430, binding = 1) readonly buffer Lights {
    Light lights[];
} lts;

layout(binding = 0) uniform sampler2DArray texArray;

uniform vec3 camPos;
uniform vec3 camFwd;
uniform vec3 camRight;
uniform vec3 camUp;
uniform float fovTan;
uniform float aspect;
uniform int numPlanes;
uniform int numLights;
uniform float ambientIntensity;
uniform vec3 ambientColor;
uniform float time;
uniform bool flashlightOn;
uniform vec3 flashPos;
uniform vec3 flashDir;
uniform float flashConeCos;
uniform vec3 flashColor;
uniform float flashIntensity;

layout(rgba8, binding = 0) writeonly uniform image2D outImage;

bool intersectPlane(vec3 ro, vec3 rd, Plane pl, out float t, out vec2 uv) {
    float denom = dot(rd, pl.n.xyz);
    if (abs(denom) < 1e-7) return false;

    t = dot(pl.p.xyz - ro, pl.n.xyz) / denom;
    if (t < 0.001) return false;

    vec3 hp = ro + t * rd;
    vec3 lv = hp - pl.p.xyz;

    float lenU = length(pl.e1.xyz);
    float lenV = length(pl.e2.xyz);
    vec3 e1n = pl.e1.xyz / lenU;
    vec3 e2n = pl.e2.xyz / lenV;

    float u = dot(lv, e1n) / lenU;
    float v = dot(lv, e2n) / lenV;

    uv = vec2(u, v);
    return u >= -0.0001 && u <= 1.0001 && v >= -0.0001 && v <= 1.0001;
}

bool shadowTest(vec3 origin, vec3 dir, float maxDist, int skipIdx) {
    for (int i = 0; i < numPlanes; i++) {
        if (i == skipIdx) continue;
        Plane sp = geo.planes[i];

        float denom = dot(dir, sp.n.xyz);
        if (abs(denom) < 1e-7) continue;

        float st = dot(sp.p.xyz - origin, sp.n.xyz) / denom;
        if (st < 0.005 || st > maxDist) continue;

        vec3 shp = origin + st * dir;
        vec3 slv = shp - sp.p.xyz;

        float lenU = length(sp.e1.xyz);
        float lenV = length(sp.e2.xyz);
        vec3 e1n = sp.e1.xyz / lenU;
        vec3 e2n = sp.e2.xyz / lenV;

        float u = dot(slv, e1n) / lenU;
        float v = dot(slv, e2n) / lenV;

        if (u >= -0.0001 && u <= 1.0001 && v >= -0.0001 && v <= 1.0001) {
            return true;
        }
    }
    return false;
}

void main() {
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    ivec2 sz = imageSize(outImage);
    if (px.x >= sz.x || px.y >= sz.y) return;

    float sx = float(px.x) / float(sz.x);
    float sy = float(px.y) / float(sz.y);

    vec2 ndc = vec2(sx * 2.0 - 1.0, sy * 2.0 - 1.0);
    ndc.x *= aspect * fovTan;
    ndc.y *= fovTan;

    vec3 rd = normalize(camFwd + ndc.x * camRight + ndc.y * camUp);

    float closestT = 1e20;
    int hitIdx = -1;
    vec2 hitUV;

    for (int i = 0; i < numPlanes; i++) {
        float t;
        vec2 uv;
        if (intersectPlane(camPos, rd, geo.planes[i], t, uv)) {
            if (t < closestT) {
                closestT = t;
                hitIdx = i;
                hitUV = uv;
            }
        }
    }

    vec3 color;

    if (hitIdx < 0) {
        color = vec3(0.01, 0.01, 0.02);
    } else {
        Plane hit = geo.planes[hitIdx];
        vec3 hp = camPos + closestT * rd;
        vec2 tc = hitUV * vec2(hit.uvScaleU, hit.uvScaleV);

        vec3 texColor = texture(texArray, vec3(tc, float(hit.matId))).rgb;

        color = ambientIntensity * ambientColor * texColor;

        for (int i = 0; i < numLights; i++) {
            Light lt = lts.lights[i];
            vec3 Lv = lt.pos.xyz - hp;
            float dist = length(Lv);
            Lv /= dist;

            float atten = lt.col.w / (1.0 + dist * dist * 0.04);

            if (!shadowTest(hp + hit.n.xyz * 0.01, Lv, dist, hitIdx)) {
                float NdotL = max(dot(hit.n.xyz, Lv), 0.0);
                color += texColor * lt.col.xyz * NdotL * atten;
            }
        }

        if (flashlightOn) {
            vec3 Lv2 = flashPos - hp;
            float dist2 = length(Lv2);
            Lv2 /= dist2;

            float cosAng = dot(-Lv2, flashDir);
            if (cosAng >= flashConeCos) {
                float spot = pow(max(0.0, (cosAng - flashConeCos) / (1.0 - flashConeCos)), 3.0);
                float atten2 = flashIntensity / (1.0 + dist2 * dist2 * 0.01);

                if (!shadowTest(hp + hit.n.xyz * 0.01, Lv2, dist2, hitIdx)) {
                    float NdotL2 = max(dot(hit.n.xyz, Lv2), 0.0);
                    color += texColor * flashColor * NdotL2 * spot * atten2;
                }
            }
        }

        float fog = 1.0 - exp(-closestT * 0.006);
        vec3 fogColor = vec3(0.005, 0.005, 0.01);
        color = mix(color, fogColor, fog * 0.4);

        color = color / (color + vec3(1.0));

        color = pow(color, vec3(1.0 / 2.2));
    }

    imageStore(outImage, px, vec4(color, 1.0));
}
)glsl";

static const char* g_vsSrc = R"glsl(
#version 450 core
out vec2 uv;
void main() {
    uint idx = gl_VertexID;
    vec2 pos = vec2((idx << 1) & 2, idx & 2);
    uv = pos;
    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
)glsl";

static const char* g_fsSrc = R"glsl(
#version 450 core
in vec2 uv;
out vec4 fragColor;
uniform sampler2D screenTex;
void main() {
    fragColor = texture(screenTex, uv);
}
)glsl";

Renderer::Renderer() = default;

Renderer::~Renderer() {
    if (m_computeProgram) glDeleteProgram(m_computeProgram);
    if (m_fsQuadProgram) glDeleteProgram(m_fsQuadProgram);
    if (m_outputTex) glDeleteTextures(1, &m_outputTex);
    if (m_texArray) glDeleteTextures(1, &m_texArray);
    if (m_planeSSBO) glDeleteBuffers(1, &m_planeSSBO);
    if (m_lightSSBO) glDeleteBuffers(1, &m_lightSSBO);
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
}

bool Renderer::checkGlError(const char* context) {
    GLenum err;
    bool hadError = false;
    while ((err = glGetError()) != GL_NO_ERROR) {
        fprintf(stderr, "OpenGL error 0x%x at %s\n", err, context);
        hadError = true;
    }
    return hadError;
}

GLuint Renderer::compileShader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        char log[1024];
        GLsizei len;
        glGetShaderInfoLog(shader, sizeof(log), &len, log);
        fprintf(stderr, "Shader compile error (%s): %.*s\n",
                type == GL_VERTEX_SHADER ? "VS" :
                type == GL_FRAGMENT_SHADER ? "FS" : "CS",
                len, log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint Renderer::linkProgram(GLuint vs, GLuint fs) {
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);

    GLint linked = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[1024];
        GLsizei len;
        glGetProgramInfoLog(prog, sizeof(log), &len, log);
        fprintf(stderr, "Program link error: %.*s\n", len, log);
        glDeleteProgram(prog);
        return 0;
    }

    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

GLuint Renderer::linkComputeProgram(const char* src) {
    GLuint shader = compileShader(GL_COMPUTE_SHADER, src);
    if (!shader) return 0;

    GLuint prog = glCreateProgram();
    glAttachShader(prog, shader);
    glLinkProgram(prog);

    GLint linked = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[1024];
        GLsizei len;
        glGetProgramInfoLog(prog, sizeof(log), &len, log);
        fprintf(stderr, "Compute program link error: %.*s\n", len, log);
        glDeleteProgram(prog);
        glDeleteShader(shader);
        return 0;
    }

    glDeleteShader(shader);
    return prog;
}

void Renderer::generateTextures() {
    const int texSize = 256;
    const int numLayers = 5;

    glGenTextures(1, &m_texArray);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_texArray);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGB8, texSize, texSize, numLayers,
                 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);

    auto upload = [&](int layer, const std::vector<uint8_t>& data) {
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer,
                        texSize, texSize, 1, GL_RGB, GL_UNSIGNED_BYTE, data.data());
    };

    upload(0, TextureGenerator::generateConcrete(texSize));
    upload(1, TextureGenerator::generateMetalFloor(texSize));
    upload(2, TextureGenerator::generateCeiling(texSize));
    upload(3, TextureGenerator::generatePillarMetal(texSize));
    upload(4, TextureGenerator::generateAccent(texSize));

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);

    checkGlError("generateTextures");
}

bool Renderer::init(int width, int height) {
    m_width = width;
    m_height = height;

    m_computeProgram = linkComputeProgram(g_computeSrc);
    if (!m_computeProgram) {
        fprintf(stderr, "Failed to compile compute shader\n");
        return false;
    }

    GLuint vs = compileShader(GL_VERTEX_SHADER, g_vsSrc);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, g_fsSrc);
    if (!vs || !fs) {
        fprintf(stderr, "Failed to compile fullscreen shaders\n");
        return false;
    }
    m_fsQuadProgram = linkProgram(vs, fs);
    if (!m_fsQuadProgram) {
        fprintf(stderr, "Failed to link fullscreen program\n");
        return false;
    }

    glGenVertexArrays(1, &m_vao);

    glGenTextures(1, &m_outputTex);
    glBindTexture(GL_TEXTURE_2D, m_outputTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_width, m_height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindImageTexture(0, m_outputTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);

    generateTextures();

    glGenBuffers(1, &m_planeSSBO);
    glGenBuffers(1, &m_lightSSBO);

    glUseProgram(m_computeProgram);
    m_uCamPos = glGetUniformLocation(m_computeProgram, "camPos");
    m_uCamFwd = glGetUniformLocation(m_computeProgram, "camFwd");
    m_uCamRight = glGetUniformLocation(m_computeProgram, "camRight");
    m_uCamUp = glGetUniformLocation(m_computeProgram, "camUp");
    m_uFovTan = glGetUniformLocation(m_computeProgram, "fovTan");
    m_uAspect = glGetUniformLocation(m_computeProgram, "aspect");
    m_uNumPlanes = glGetUniformLocation(m_computeProgram, "numPlanes");
    m_uNumLights = glGetUniformLocation(m_computeProgram, "numLights");
    m_uAmbientIntensity = glGetUniformLocation(m_computeProgram, "ambientIntensity");
    m_uAmbientColor = glGetUniformLocation(m_computeProgram, "ambientColor");
    m_uTime = glGetUniformLocation(m_computeProgram, "time");
    m_uFlashOn = glGetUniformLocation(m_computeProgram, "flashlightOn");
    m_uFlashPos = glGetUniformLocation(m_computeProgram, "flashPos");
    m_uFlashDir = glGetUniformLocation(m_computeProgram, "flashDir");
    m_uFlashConeCos = glGetUniformLocation(m_computeProgram, "flashConeCos");
    m_uFlashColor = glGetUniformLocation(m_computeProgram, "flashColor");
    m_uFlashIntensity = glGetUniformLocation(m_computeProgram, "flashIntensity");

    GLuint texLoc = glGetUniformLocation(m_computeProgram, "texArray");
    glUniform1i(texLoc, 0);

    glUseProgram(0);

    checkGlError("init");
    return true;
}

void Renderer::resize(int width, int height) {
    m_width = width;
    m_height = height;

    glBindTexture(GL_TEXTURE_2D, m_outputTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_width, m_height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindImageTexture(0, m_outputTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
}

void Renderer::loadScene(const Level& level) {
    m_numPlanes = static_cast<int>(level.surfaces.size());
    m_numLights = static_cast<int>(level.lights.size());

    std::vector<GPUPlane> gpuPlanes(m_numPlanes);
    for (int i = 0; i < m_numPlanes; i++) {
        const auto& s = level.surfaces[i];
        gpuPlanes[i].p = glm::vec4(s.position, 0.0f);
        gpuPlanes[i].e1 = glm::vec4(s.edge1, 0.0f);
        gpuPlanes[i].e2 = glm::vec4(s.edge2, 0.0f);
        gpuPlanes[i].n = glm::vec4(s.normal, 0.0f);
        gpuPlanes[i].matId = s.materialId;
        gpuPlanes[i].uvScaleU = s.uvScaleU;
        gpuPlanes[i].uvScaleV = s.uvScaleV;
        gpuPlanes[i].padding = 0.0f;
    }

    std::vector<GPULight> gpuLights(m_numLights);
    for (int i = 0; i < m_numLights; i++) {
        const auto& l = level.lights[i];
        gpuLights[i].pos = glm::vec4(l.position, 0.0f);
        gpuLights[i].col = glm::vec4(l.color, l.intensity);
    }

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_planeSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 sizeof(GPUPlane) * m_numPlanes,
                 gpuPlanes.data(), GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_planeSSBO);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_lightSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 sizeof(GPULight) * m_numLights,
                 gpuLights.data(), GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_lightSSBO);

    checkGlError("loadScene");
}

void Renderer::render(const glm::vec3& camPos, const glm::vec3& camFwd,
                      const glm::vec3& camRight, const glm::vec3& camUp,
                      float fovTan, float aspect,
                      bool flashOn, const glm::vec3& flashPos,
                      const glm::vec3& flashDir, float flashConeDeg,
                      float time) {
    glUseProgram(m_computeProgram);

    float coneCos = std::cos(glm::radians(flashConeDeg * 0.5f));

    glUniform3fv(m_uCamPos, 1, &camPos[0]);
    glUniform3fv(m_uCamFwd, 1, &camFwd[0]);
    glUniform3fv(m_uCamRight, 1, &camRight[0]);
    glUniform3fv(m_uCamUp, 1, &camUp[0]);
    glUniform1f(m_uFovTan, fovTan);
    glUniform1f(m_uAspect, aspect);
    glUniform1i(m_uNumPlanes, m_numPlanes);
    glUniform1i(m_uNumLights, m_numLights);
    glUniform1f(m_uAmbientIntensity, 0.045f);
    glUniform3f(m_uAmbientColor, 0.03f, 0.03f, 0.05f);
    glUniform1f(m_uTime, time);
    glUniform1i(m_uFlashOn, flashOn ? 1 : 0);
    glUniform3fv(m_uFlashPos, 1, &flashPos[0]);
    glUniform3fv(m_uFlashDir, 1, &flashDir[0]);
    glUniform1f(m_uFlashConeCos, coneCos);
    glUniform3f(m_uFlashColor, 0.9f, 0.75f, 0.5f);
    glUniform1f(m_uFlashIntensity, 25.0f);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_texArray);
    glBindImageTexture(0, m_outputTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);

    int groupsX = (m_width + 15) / 16;
    int groupsY = (m_height + 15) / 16;
    glDispatchCompute(groupsX, groupsY, 1);

    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

    glUseProgram(m_fsQuadProgram);
    glBindVertexArray(m_vao);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_outputTex);
    GLint texLoc = glGetUniformLocation(m_fsQuadProgram, "screenTex");
    glUniform1i(texLoc, 0);

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glBindVertexArray(0);
    glUseProgram(0);

    checkGlError("render");
}

// Include was missing for GLuint, already included via glew.h
