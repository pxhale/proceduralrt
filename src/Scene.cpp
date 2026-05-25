#include "Scene.h"

void Level::addPlane(const glm::vec3& pos, const glm::vec3& e1, const glm::vec3& e2,
                     const glm::vec3& n, int mat, float uvU, float uvV) {
    surfaces.push_back({pos, e1, e2, n, mat, uvU, uvV});
}

void Level::addBox(const glm::vec3& center, const glm::vec3& size,
                   int mat, float uvU, float uvV) {
    float hx = size.x * 0.5f;
    float hy = size.y * 0.5f;
    float hz = size.z * 0.5f;

    float minX = center.x - hx;
    float minY = center.y - hy;
    float minZ = center.z - hz;

    // +X face
    addPlane(glm::vec3(center.x + hx, minY, minZ),
             glm::vec3(0, 0, size.z),
             glm::vec3(0, size.y, 0),
             glm::vec3(1, 0, 0), mat, uvU, uvV);
    // -X face
    addPlane(glm::vec3(center.x - hx, minY, minZ),
             glm::vec3(0, 0, size.z),
             glm::vec3(0, size.y, 0),
             glm::vec3(-1, 0, 0), mat, uvU, uvV);
    // +Z face
    addPlane(glm::vec3(minX, minY, center.z + hz),
             glm::vec3(size.x, 0, 0),
             glm::vec3(0, size.y, 0),
             glm::vec3(0, 0, 1), mat, uvU, uvV);
    // -Z face
    addPlane(glm::vec3(minX, minY, center.z - hz),
             glm::vec3(size.x, 0, 0),
             glm::vec3(0, size.y, 0),
             glm::vec3(0, 0, -1), mat, uvU, uvV);
}

void Level::addRoom(const glm::vec3& min, const glm::vec3& max,
                    int wallMat, int floorMat, int ceilMat, float uvScale) {
    glm::vec3 size = max - min;

    // Floor
    addPlane(glm::vec3(min.x, min.y, min.z),
             glm::vec3(size.x, 0, 0),
             glm::vec3(0, 0, size.z),
             glm::vec3(0, 1, 0),
             floorMat, size.x / uvScale, size.z / uvScale);

    // Ceiling
    addPlane(glm::vec3(min.x, max.y, min.z),
             glm::vec3(size.x, 0, 0),
             glm::vec3(0, 0, size.z),
             glm::vec3(0, -1, 0),
             ceilMat, size.x / uvScale, size.z / uvScale);

    // +Z wall (front)
    addPlane(glm::vec3(min.x, min.y, max.z),
             glm::vec3(size.x, 0, 0),
             glm::vec3(0, size.y, 0),
             glm::vec3(0, 0, -1),
             wallMat, size.x / uvScale, size.y / uvScale);

    // -Z wall (back)
    addPlane(glm::vec3(min.x, min.y, min.z),
             glm::vec3(size.x, 0, 0),
             glm::vec3(0, size.y, 0),
             glm::vec3(0, 0, 1),
             wallMat, size.x / uvScale, size.y / uvScale);

    // -X wall (left)
    addPlane(glm::vec3(min.x, min.y, min.z),
             glm::vec3(0, 0, size.z),
             glm::vec3(0, size.y, 0),
             glm::vec3(1, 0, 0),
             wallMat, size.z / uvScale, size.y / uvScale);

    // +X wall (right)
    addPlane(glm::vec3(max.x, min.y, min.z),
             glm::vec3(0, 0, size.z),
             glm::vec3(0, size.y, 0),
             glm::vec3(-1, 0, 0),
             wallMat, size.z / uvScale, size.y / uvScale);
}

Level Level::createDoom3Room() {
    Level level;

    // Room dimensions: 20 x 5 x 16 (x, y, z)
    glm::vec3 roomMin(-10.0f, 0.0f, -8.0f);
    glm::vec3 roomMax(10.0f, 5.0f, 8.0f);

    level.floorY = 0.0f;
    level.ceilingY = 5.0f;
    level.boundsMinX = -10.0f;
    level.boundsMaxX = 10.0f;
    level.boundsMinZ = -8.0f;
    level.boundsMaxZ = 8.0f;

    // Materials: 0=concrete, 1=metalfloor, 2=ceiling, 3=pillar, 4=accent
    level.addRoom(roomMin, roomMax,
                  0,    // wall: concrete
                  1,    // floor: metal
                  2,    // ceiling: dark
                  5.0f);

    // Pillar 1 at (-4, 0, -2)
    level.addBox(glm::vec3(-4.0f, 2.5f, -2.0f),
                 glm::vec3(1.5f, 5.0f, 1.5f),
                 3, 2.0f, 5.0f);

    // Pillar 2 at (4, 0, 3)
    level.addBox(glm::vec3(4.0f, 2.5f, 3.0f),
                 glm::vec3(1.5f, 5.0f, 1.5f),
                 3, 2.0f, 5.0f);

    // Crate 1 at (7, 0, -5)
    level.addBox(glm::vec3(7.0f, 0.75f, -5.0f),
                 glm::vec3(2.0f, 1.5f, 2.0f),
                 4, 2.0f, 1.5f);

    // Crate 2 at (-7, 0, 5)
    level.addBox(glm::vec3(-7.0f, 0.5f, 5.0f),
                 glm::vec3(1.5f, 1.0f, 1.5f),
                 4, 1.5f, 1.0f);

    // Lights
    level.lights.push_back({glm::vec3(0.0f, 4.5f, 0.0f),
                            glm::vec3(1.0f, 0.55f, 0.15f), 14.0f});

    level.lights.push_back({glm::vec3(-7.0f, 4.5f, -5.0f),
                            glm::vec3(0.15f, 0.35f, 0.8f), 7.0f});

    level.lights.push_back({glm::vec3(7.0f, 1.5f, 6.0f),
                            glm::vec3(0.9f, 0.08f, 0.04f), 4.0f});

    // Player spawn
    level.playerSpawn = glm::vec3(0.0f, 1.0f, -6.0f);
    level.playerYaw = 0.0f;

    return level;
}
