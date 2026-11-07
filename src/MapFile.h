#pragma once

#include <array>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include "Scene.h"

// Axis-aligned brush, the editable primitive of the level editor. Brushes own
// six independently textured faces; the face order is +X, -X, +Y, -Y, +Z, -Z.
struct Brush {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
    std::array<int, 6> faceMaterials{0, 0, 0, 0, 0, 0};
    float uvScaleU = 1.0f;
    float uvScaleV = 1.0f;
    float roughness = Lighting::kDefaultRoughness;
    bool solid = true;
    std::string name;

    glm::vec3 center() const { return (min + max) * 0.5f; }
    glm::vec3 size() const { return max - min; }
    void setMaterial(int mat) { faceMaterials.fill(mat); }
};

// Free-floating quad (light panels, trim strips, decals). The normal is
// derived from the winding: +normalize(cross(edge1, edge2)).
struct MapQuad {
    glm::vec3 position{0.0f};
    glm::vec3 edge1{0.0f};
    glm::vec3 edge2{0.0f};
    int materialId = 0;
    float uvScaleU = 1.0f;
    float uvScaleV = 1.0f;
    float roughness = Lighting::kDefaultRoughness;
    glm::vec3 emissive{0.0f};
    std::string name;
};

// Full map document. This is what the .rtmap format stores and what the
// editor manipulates; compileLevel() turns it into a renderable/collidable
// Level.
struct MapData {
    std::vector<Brush> brushes;
    std::vector<MapQuad> quads;
    std::vector<LightDef> lights;
    glm::vec3 roomMin{-10.0f, 0.0f, -8.0f};
    glm::vec3 roomMax{10.0f, 5.0f, 8.0f};
    glm::vec3 playerSpawn{0.0f, 1.0f, 0.0f};
    float playerYaw = 0.0f;  // stored/serialized in degrees
    Environment env;
};

namespace MapFile {
    // The shipped default level, built from the same brush list the editor edits.
    MapData createDefaultMap();

    // Compile a map document into a Level (surfaces + collision bounds).
    Level compileLevel(const MapData& map);

    // Human-readable .rtmap text format. Version 2 adds per-face brush
    // materials, light types and environment settings while still reading v1.
    bool save(const MapData& map, const std::string& path);
    bool load(const std::string& path, MapData& outMap);
}
