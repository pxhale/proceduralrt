#include "Scene.h"
#include "MapFile.h"

void Level::addPlane(const glm::vec3& pos, const glm::vec3& e1, const glm::vec3& e2,
                     const glm::vec3& n, int mat, float uvU, float uvV,
                     float rough, const glm::vec3& emissive, bool solid) {
    surfaces.push_back({pos, e1, e2, n, mat, uvU, uvV, solid, rough, emissive});
}

void Level::addBrush(const glm::vec3& min, const glm::vec3& max,
                     const std::array<int, 6>& faceMaterials,
                     float uvU, float uvV, float rough,
                     const glm::vec3& emissive, bool solid) {
    const glm::vec3 size = max - min;

    auto face = [&](int index, const glm::vec3& pos, const glm::vec3& e1,
                    const glm::vec3& e2, const glm::vec3& n) {
        addPlane(pos, e1, e2, n, faceMaterials[index], uvU, uvV, rough,
                 emissive, solid);
    };

    // +X
    face(0, glm::vec3(max.x, min.y, min.z),
         glm::vec3(0.0f, 0.0f, size.z),
         glm::vec3(0.0f, size.y, 0.0f),
         glm::vec3(1.0f, 0.0f, 0.0f));
    // -X
    face(1, glm::vec3(min.x, min.y, min.z),
         glm::vec3(0.0f, 0.0f, size.z),
         glm::vec3(0.0f, size.y, 0.0f),
         glm::vec3(-1.0f, 0.0f, 0.0f));
    // +Y (top)
    face(2, glm::vec3(min.x, max.y, min.z),
         glm::vec3(size.x, 0.0f, 0.0f),
         glm::vec3(0.0f, 0.0f, size.z),
         glm::vec3(0.0f, 1.0f, 0.0f));
    // -Y (bottom)
    face(3, glm::vec3(min.x, min.y, min.z),
         glm::vec3(size.x, 0.0f, 0.0f),
         glm::vec3(0.0f, 0.0f, size.z),
         glm::vec3(0.0f, -1.0f, 0.0f));
    // +Z
    face(4, glm::vec3(min.x, min.y, max.z),
         glm::vec3(size.x, 0.0f, 0.0f),
         glm::vec3(0.0f, size.y, 0.0f),
         glm::vec3(0.0f, 0.0f, 1.0f));
    // -Z
    face(5, glm::vec3(min.x, min.y, min.z),
         glm::vec3(size.x, 0.0f, 0.0f),
         glm::vec3(0.0f, size.y, 0.0f),
         glm::vec3(0.0f, 0.0f, -1.0f));

    if (solid) {
        solids.push_back({min, max});
    }
}

void Level::addBox(const glm::vec3& center, const glm::vec3& size,
                   int mat, float uvU, float uvV,
                   float rough, const glm::vec3& emissive) {
    const glm::vec3 min = center - size * 0.5f;
    const glm::vec3 max = center + size * 0.5f;
    addBrush(min, max, {mat, mat, mat, mat, mat, mat},
             uvU, uvV, rough, emissive, true);
}

void Level::addRoom(const glm::vec3& min, const glm::vec3& max,
                    int wallMat, int floorMat, int ceilMat, float uvScale,
                    float wallRough, float floorRough, float ceilRough) {
    glm::vec3 size = max - min;

    // Floor
    addPlane(glm::vec3(min.x, min.y, min.z),
             glm::vec3(size.x, 0, 0),
             glm::vec3(0, 0, size.z),
             glm::vec3(0, 1, 0),
             floorMat, size.x / uvScale, size.z / uvScale, floorRough);

    // Ceiling
    addPlane(glm::vec3(min.x, max.y, min.z),
             glm::vec3(size.x, 0, 0),
             glm::vec3(0, 0, size.z),
             glm::vec3(0, -1, 0),
             ceilMat, size.x / uvScale, size.z / uvScale, ceilRough);

    // +Z wall (front)
    addPlane(glm::vec3(min.x, min.y, max.z),
             glm::vec3(size.x, 0, 0),
             glm::vec3(0, size.y, 0),
             glm::vec3(0, 0, -1),
             wallMat, size.x / uvScale, size.y / uvScale, wallRough);

    // -Z wall (back)
    addPlane(glm::vec3(min.x, min.y, min.z),
             glm::vec3(size.x, 0, 0),
             glm::vec3(0, size.y, 0),
             glm::vec3(0, 0, 1),
             wallMat, size.x / uvScale, size.y / uvScale, wallRough);

    // -X wall (left)
    addPlane(glm::vec3(min.x, min.y, min.z),
             glm::vec3(0, 0, size.z),
             glm::vec3(0, size.y, 0),
             glm::vec3(1, 0, 0),
             wallMat, size.z / uvScale, size.y / uvScale, wallRough);

    // +X wall (right)
    addPlane(glm::vec3(max.x, min.y, min.z),
             glm::vec3(0, 0, size.z),
             glm::vec3(0, size.y, 0),
             glm::vec3(-1, 0, 0),
             wallMat, size.z / uvScale, size.y / uvScale, wallRough);
}

// The shipped level is just the default map document compiled to a Level,
// sharing the brush list the in-engine editor manipulates.
Level Level::createDoom3Room() {
    return MapFile::compileLevel(MapFile::createDefaultMap());
}
