#pragma once

#include <array>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include "Lighting.h"

// A single ray-traced quad. Level geometry is still built from planar quads;
// brushes are compiled down to six of these.
struct Surface {
    glm::vec3 position;
    glm::vec3 edge1;
    glm::vec3 edge2;
    glm::vec3 normal;
    int materialId = 0;
    float uvScaleU = 1.0f;
    float uvScaleV = 1.0f;
    bool solid = false;   // participates in player collision
    float roughness = Lighting::kDefaultRoughness;
    glm::vec3 emissive{0.0f}; // HDR self-illumination (0 = not emissive)
};

enum class LightType : int {
    Point = 0,
    Spot = 1,
    Sun = 2,
};

struct LightDef {
    std::string name;
    glm::vec3 position{0.0f};
    glm::vec3 direction{0.0f, -1.0f, 0.0f};
    glm::vec3 color{1.0f};
    float intensity = 1.0f;
    float radius = Lighting::kDefaultLightRadius; // source radius, softens falloff
    float range = 0.0f;       // 0 = unbounded, otherwise fade out at this distance
    float innerConeDeg = 25.0f;
    float outerConeDeg = 45.0f;
    float softness = 1.0f;    // shadow penumbra multiplier
    LightType type = LightType::Point;
    bool castsShadow = true;
    bool flicker = false;
    bool enabled = true;
};

struct Environment {
    glm::vec3 ambientColor{0.07f, 0.08f, 0.11f};
    float ambientIntensity = 0.14f;
    glm::vec3 fogColor{0.004f, 0.004f, 0.008f};
    float fogDensity = 0.006f;
    float exposure = 0.85f;
    float bloomStrength = 0.12f;
    float bloomThreshold = 1.0f;
};

struct SolidBox {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
};

struct Level {
    std::vector<Surface> surfaces;
    std::vector<LightDef> lights;
    std::vector<SolidBox> solids;
    Environment env;
    glm::vec3 playerSpawn{0.0f};
    float playerYaw = 0.0f;
    float floorY = 0.0f;
    float ceilingY = 5.0f;
    float boundsMinX = -10.0f;
    float boundsMaxX = 10.0f;
    float boundsMinZ = -8.0f;
    float boundsMaxZ = 8.0f;

    void addPlane(const glm::vec3& pos, const glm::vec3& e1, const glm::vec3& e2,
                  const glm::vec3& n, int mat, float uvU, float uvV,
                  float rough = Lighting::kDefaultRoughness,
                  const glm::vec3& emissive = glm::vec3(0.0f),
                  bool solid = false);

    // Six-faced box. Face order is +X, -X, +Y, -Y, +Z, -Z.
    void addBrush(const glm::vec3& min, const glm::vec3& max,
                  const std::array<int, 6>& faceMaterials,
                  float uvU, float uvV, float rough,
                  const glm::vec3& emissive = glm::vec3(0.0f),
                  bool solid = true);

    void addBox(const glm::vec3& center, const glm::vec3& size,
                int mat, float uvU, float uvV,
                float rough = Lighting::kDefaultRoughness,
                const glm::vec3& emissive = glm::vec3(0.0f));

    void addRoom(const glm::vec3& min, const glm::vec3& max,
                 int wallMat, int floorMat, int ceilMat, float uvScale,
                 float wallRough = 0.85f,
                 float floorRough = 0.45f,
                 float ceilRough = 0.9f);

    static Level createDoom3Room();
};
