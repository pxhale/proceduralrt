#pragma once

#include <vector>
#include <glm/glm.hpp>

struct Surface {
    glm::vec3 position;
    glm::vec3 edge1;
    glm::vec3 edge2;
    glm::vec3 normal;
    int materialId = 0;
    float uvScaleU = 1.0f;
    float uvScaleV = 1.0f;
};

struct LightDef {
    glm::vec3 position;
    glm::vec3 color;
    float intensity = 1.0f;
};

struct Level {
    std::vector<Surface> surfaces;
    std::vector<LightDef> lights;
    glm::vec3 playerSpawn{0.0f};
    float playerYaw = 0.0f;
    float floorY = 0.0f;
    float ceilingY = 5.0f;
    float boundsMinX = -10.0f;
    float boundsMaxX = 10.0f;
    float boundsMinZ = -8.0f;
    float boundsMaxZ = 8.0f;

    void addPlane(const glm::vec3& pos, const glm::vec3& e1, const glm::vec3& e2,
                  const glm::vec3& n, int mat, float uvU, float uvV);

    void addBox(const glm::vec3& center, const glm::vec3& size,
                int mat, float uvU, float uvV);

    void addRoom(const glm::vec3& min, const glm::vec3& max,
                 int wallMat, int floorMat, int ceilMat, float uvScale);

    static Level createDoom3Room();
};
