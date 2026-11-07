#include "MapFile.h"
#include "TextureGen.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace {

// Round-trip exact float printing for the text format (%.9g guarantees a
// float32 -> text -> float32 round trip).
void appendFloat(std::string& out, float v) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.9g", v);
    out += buf;
}

// Split a line into whitespace-delimited tokens, dropping '#' comments.
std::vector<std::string> tokenize(const std::string& line) {
    std::vector<std::string> tokens;
    std::string comment = line.substr(0, line.find('#'));
    std::istringstream iss(comment);
    std::string tok;
    while (iss >> tok) {
        tokens.push_back(tok);
    }
    return tokens;
}

bool parseFloat(const std::string& text, float* out, int lineNo) {
    try {
        size_t used = 0;
        *out = std::stof(text, &used);
        if (used != text.size()) throw std::invalid_argument("trailing");
    } catch (...) {
        fprintf(stderr, "rtmap: line %d: expected number, got '%s'\n",
                lineNo, text.c_str());
        return false;
    }
    return true;
}

bool parseFloats(const std::vector<std::string>& tokens, size_t first,
                 float* out, int count, int lineNo) {
    for (int i = 0; i < count; i++) {
        size_t idx = first + static_cast<size_t>(i);
        if (idx >= tokens.size()) {
            fprintf(stderr, "rtmap: line %d: not enough numeric fields (expected %d)\n",
                    lineNo, count);
            return false;
        }
        if (!parseFloat(tokens[idx], &out[i], lineNo)) return false;
    }
    return true;
}

bool parseOptionalFloat(const std::vector<std::string>& tokens, size_t idx,
                        float* out, int lineNo) {
    if (idx >= tokens.size()) return true;
    return parseFloat(tokens[idx], out, lineNo);
}

bool parseBool(const std::vector<std::string>& tokens, size_t idx,
               bool* out, int lineNo) {
    if (idx >= tokens.size()) return true;
    const std::string& t = tokens[idx];
    if (t == "0" || t == "false" || t == "no") {
        *out = false;
    } else if (t == "1" || t == "true" || t == "yes") {
        *out = true;
    } else {
        fprintf(stderr, "rtmap: line %d: expected boolean, got '%s'\n",
                lineNo, t.c_str());
        return false;
    }
    return true;
}

bool validMaterial(int mat, int lineNo) {
    if (mat < 0 || mat >= kNumMaterials) {
        fprintf(stderr, "rtmap: line %d: material id %d out of range (0-%d)\n",
                lineNo, mat, kNumMaterials - 1);
        return false;
    }
    return true;
}

bool validateBrush(const Brush& b, int lineNo) {
    if (b.min.x >= b.max.x || b.min.y >= b.max.y || b.min.z >= b.max.z) {
        fprintf(stderr, "rtmap: line %d: brush min must be less than max on every axis\n",
                lineNo);
        return false;
    }
    for (int m : b.faceMaterials) {
        if (!validMaterial(m, lineNo)) return false;
    }
    return true;
}

bool validateQuad(const MapQuad& q, int lineNo) {
    if (glm::length(glm::cross(q.edge1, q.edge2)) < 1e-6f) {
        fprintf(stderr, "rtmap: line %d: quad edges must not be parallel or zero\n",
                lineNo);
        return false;
    }
    return validMaterial(q.materialId, lineNo);
}

// Reads the trailing optional shadow/flicker booleans shared by all light
// types. `idx` points at the first optional token.
bool parseLightFlags(const std::vector<std::string>& tokens, size_t idx,
                     LightDef& light, int lineNo) {
    if (!parseBool(tokens, idx, &light.castsShadow, lineNo)) return false;
    if (!parseBool(tokens, idx + 1, &light.flicker, lineNo)) return false;
    return true;
}

bool parseLightV2(const std::vector<std::string>& tokens, LightDef& light,
                  int lineNo) {
    const std::string& type = tokens[1];
    if (type == "point") {
        // light point x y z r g b intensity radius [shadow] [flicker]
        float v[8];
        if (!parseFloats(tokens, 2, v, 8, lineNo)) return false;
        light.type = LightType::Point;
        light.position = glm::vec3(v[0], v[1], v[2]);
        light.color = glm::vec3(v[3], v[4], v[5]);
        light.intensity = v[6];
        light.radius = v[7];
        if (tokens.size() >= 14) {
            if (!parseFloat(tokens[10], &light.range, lineNo)) return false;
            if (!parseFloat(tokens[11], &light.softness, lineNo)) return false;
            return parseLightFlags(tokens, 12, light, lineNo);
        }
        return parseLightFlags(tokens, 10, light, lineNo);
    }
    if (type == "spot") {
        // light spot x y z dx dy dz r g b intensity radius inner outer [shadow] [flicker]
        float v[13];
        if (!parseFloats(tokens, 2, v, 13, lineNo)) return false;
        light.type = LightType::Spot;
        light.position = glm::vec3(v[0], v[1], v[2]);
        light.direction = glm::vec3(v[3], v[4], v[5]);
        light.color = glm::vec3(v[6], v[7], v[8]);
        light.intensity = v[9];
        light.radius = v[10];
        light.innerConeDeg = v[11];
        light.outerConeDeg = v[12];
        if (tokens.size() >= 19) {
            if (!parseFloat(tokens[15], &light.range, lineNo)) return false;
            if (!parseFloat(tokens[16], &light.softness, lineNo)) return false;
            return parseLightFlags(tokens, 17, light, lineNo);
        }
        return parseLightFlags(tokens, 15, light, lineNo);
    }
    if (type == "sun") {
        // light sun dx dy dz r g b intensity softness [shadow] [flicker]
        float v[8];
        if (!parseFloats(tokens, 2, v, 8, lineNo)) return false;
        light.type = LightType::Sun;
        light.direction = glm::vec3(v[0], v[1], v[2]);
        light.color = glm::vec3(v[3], v[4], v[5]);
        light.intensity = v[6];
        light.softness = v[7];
        return parseLightFlags(tokens, 10, light, lineNo);
    }
    fprintf(stderr, "rtmap: line %d: unknown light type '%s' (expected point/spot/sun)\n",
            lineNo, type.c_str());
    return false;
}

bool validateLight(const LightDef& light, int lineNo) {
    if (light.innerConeDeg < 0.0f || light.outerConeDeg <= 0.0f ||
        light.innerConeDeg > light.outerConeDeg || light.outerConeDeg >= 180.0f) {
        fprintf(stderr, "rtmap: line %d: invalid spot cone angles\n", lineNo);
        return false;
    }
    if (light.intensity < 0.0f || light.radius < 0.0f || light.range < 0.0f ||
        light.softness <= 0.0f) {
        fprintf(stderr, "rtmap: line %d: invalid light intensity/radius/range/softness\n",
                lineNo);
        return false;
    }
    return true;
}

} // namespace

MapData MapFile::createDefaultMap() {
    MapData map;

    // Room: 20 x 5 x 16 (x, y, z)
    map.roomMin = glm::vec3(-10.0f, 0.0f, -8.0f);
    map.roomMax = glm::vec3(10.0f, 5.0f, 8.0f);

    // Material ids (see TextureGen.h): 0 concrete, 1 metal floor, 2 ceiling
    // tile, 3 brushed metal, 4 painted accent, 5 rusted metal, 6 brick,
    // 7 wood planks, 8 hazard stripe, 9 steel panel.
    auto addBrush = [&](const glm::vec3& mn, const glm::vec3& mx, int mat,
                        float uvU, float uvV, float rough) {
        Brush b;
        b.min = mn;
        b.max = mx;
        b.setMaterial(mat);
        b.uvScaleU = uvU;
        b.uvScaleV = uvV;
        b.roughness = rough;
        map.brushes.push_back(b);
    };
    auto addQuad = [&](const glm::vec3& pos, const glm::vec3& e1,
                       const glm::vec3& e2, int mat, float uvU, float uvV,
                       float rough, const glm::vec3& emissive) {
        MapQuad q;
        q.position = pos;
        q.edge1 = e1;
        q.edge2 = e2;
        q.materialId = mat;
        q.uvScaleU = uvU;
        q.uvScaleV = uvV;
        q.roughness = rough;
        q.emissive = emissive;
        map.quads.push_back(q);
    };
    auto addLight = [&](const glm::vec3& pos, const glm::vec3& col,
                        float intensity, float radius) {
        LightDef l;
        l.position = pos;
        l.color = col;
        l.intensity = intensity;
        l.radius = radius;
        map.lights.push_back(l);
    };

    // --- Props ------------------------------------------------------------
    // Brick wainscot panel on the back (-Z) wall
    addBrush(glm::vec3(-8.0f, 0.0f, -8.0f), glm::vec3(-2.0f, 3.2f, -7.7f),
             6, 4.0f, 1.5f, 0.9f);

    // Riveted steel vent high on the right (+X) wall
    addBrush(glm::vec3(9.7f, 2.4f, -2.0f), glm::vec3(10.0f, 4.4f, 2.0f),
             9, 2.5f, 1.3f, 0.5f);

    // Hazard-striped safety curb along the front (+Z) wall
    addBrush(glm::vec3(-6.0f, 0.0f, 7.3f), glm::vec3(6.0f, 0.6f, 8.0f),
             8, 6.0f, 0.5f, 0.4f);

    // Pillars - shiny machined metal
    addBrush(glm::vec3(-4.75f, 0.0f, -2.75f), glm::vec3(-3.25f, 5.0f, -1.25f),
             3, 2.0f, 5.0f, 0.3f);
    addBrush(glm::vec3(3.25f, 0.0f, 2.25f), glm::vec3(4.75f, 5.0f, 3.75f),
             3, 2.0f, 5.0f, 0.3f);

    // Wooden crate, painted crate, rusted crate
    addBrush(glm::vec3(6.0f, 0.0f, -6.0f), glm::vec3(8.0f, 1.5f, -4.0f),
             7, 2.0f, 1.5f, 0.45f);
    addBrush(glm::vec3(-7.75f, 0.0f, 4.25f), glm::vec3(-6.25f, 1.0f, 5.75f),
             4, 1.5f, 1.0f, 0.4f);
    addBrush(glm::vec3(-3.1f, 0.0f, 4.4f), glm::vec3(-1.9f, 1.2f, 5.6f),
             5, 1.2f, 1.2f, 0.7f);

    // --- Emissive quads (HDR colors pre-compensated for the accent albedo) -
    // Ceiling light panels
    addQuad(glm::vec3(-8.0f, 4.97f, -2.0f),
            glm::vec3(5.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 4.0f),
            10, 2.5f, 2.0f, 0.35f, glm::vec3(4.0f, 12.0f, 24.0f));
    addQuad(glm::vec3(3.0f, 4.97f, -2.0f),
            glm::vec3(5.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 4.0f),
            10, 2.5f, 2.0f, 0.35f, glm::vec3(4.0f, 12.0f, 24.0f));

    // Warning strips along the base of the back and right walls
    addQuad(glm::vec3(-3.5f, 0.15f, -7.98f),
            glm::vec3(7.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.12f, 0.0f),
            4, 7.0f, 0.15f, 0.3f, glm::vec3(3.0f, 1.2f, 0.3f));
    addQuad(glm::vec3(9.98f, 0.25f, 2.0f),
            glm::vec3(0.0f, 0.0f, 4.5f), glm::vec3(0.0f, 0.15f, 0.0f),
            4, 4.5f, 0.15f, 0.3f, glm::vec3(2.5f, 0.9f, 0.2f));

    // --- Lights -----------------------------------------------------------
    addLight(glm::vec3(0.0f, 4.5f, 0.0f),
             glm::vec3(1.0f, 0.62f, 0.28f), 70.0f, 0.6f);   // warm lamp
    addLight(glm::vec3(-7.0f, 4.3f, -5.0f),
             glm::vec3(0.20f, 0.45f, 1.0f), 35.0f, 0.5f);   // blue fill
    addLight(glm::vec3(7.0f, 1.3f, 6.0f),
             glm::vec3(1.0f, 0.12f, 0.05f), 22.0f, 0.35f);  // red emergency
    addLight(glm::vec3(-7.0f, 4.5f, 5.5f),
             glm::vec3(1.0f, 0.80f, 0.50f), 30.0f, 0.55f);  // amber fill
    addLight(glm::vec3(6.5f, 4.4f, -5.5f),
             glm::vec3(0.35f, 0.80f, 0.90f), 32.0f, 0.6f);  // teal counter
    // Wide cool lights matching the emissive ceiling panels (emissive
    // surfaces are not sampled as light sources, so back them with lights).
    addLight(glm::vec3(-5.5f, 4.6f, 0.0f),
             glm::vec3(0.80f, 0.90f, 1.0f), 45.0f, 1.5f);
    addLight(glm::vec3(5.5f, 4.6f, 0.0f),
             glm::vec3(0.80f, 0.90f, 1.0f), 45.0f, 1.5f);

    // A tight downward spot over the central floor to show off light types.
    LightDef spot;
    spot.type = LightType::Spot;
    spot.position = glm::vec3(0.0f, 4.75f, 0.0f);
    spot.direction = glm::vec3(0.0f, -1.0f, 0.0f);
    spot.color = glm::vec3(1.0f, 0.72f, 0.42f);
    spot.intensity = 30.0f;
    spot.radius = 0.35f;
    spot.innerConeDeg = 18.0f;
    spot.outerConeDeg = 42.0f;
    map.lights.push_back(spot);

    map.playerSpawn = glm::vec3(0.0f, 0.05f, -6.0f);
    map.playerYaw = 0.0f;

    map.env.ambientColor = glm::vec3(0.07f, 0.08f, 0.11f);
    map.env.ambientIntensity = 0.14f;
    map.env.fogColor = glm::vec3(0.004f, 0.004f, 0.008f);
    map.env.fogDensity = 0.006f;
    map.env.exposure = 0.85f;
    map.env.bloomStrength = 0.12f;
    map.env.bloomThreshold = 1.0f;

    return map;
}

Level MapFile::compileLevel(const MapData& map) {
    Level level;

    // Room shell (walls: concrete 0, floor: metal 1, ceiling: dark 2).
    level.addRoom(map.roomMin, map.roomMax, 0, 1, 2, 5.0f);

    for (const Brush& b : map.brushes) {
        level.addBrush(b.min, b.max, b.faceMaterials, b.uvScaleU, b.uvScaleV,
                       b.roughness, glm::vec3(0.0f), b.solid);
    }

    for (const MapQuad& q : map.quads) {
        glm::vec3 n = glm::normalize(glm::cross(q.edge1, q.edge2));
        level.addPlane(q.position, q.edge1, q.edge2, n, q.materialId,
                       q.uvScaleU, q.uvScaleV, q.roughness, q.emissive);
    }

    level.lights = map.lights;
    level.env = map.env;
    level.playerSpawn = map.playerSpawn;
    level.playerYaw = glm::radians(map.playerYaw);
    level.floorY = map.roomMin.y;
    level.ceilingY = map.roomMax.y;
    level.boundsMinX = map.roomMin.x;
    level.boundsMaxX = map.roomMax.x;
    level.boundsMinZ = map.roomMin.z;
    level.boundsMaxZ = map.roomMax.z;

    return level;
}

bool MapFile::save(const MapData& map, const std::string& path) {
    std::ofstream out(path);
    if (!out) {
        fprintf(stderr, "rtmap: cannot open '%s' for writing\n", path.c_str());
        return false;
    }

    std::string text;
    text += "# ProceduralRT map file\n";
    text += "rtmap 2\n\n";

    text += "room ";
    appendFloat(text, map.roomMin.x); text += ' ';
    appendFloat(text, map.roomMin.y); text += ' ';
    appendFloat(text, map.roomMin.z); text += ' ';
    appendFloat(text, map.roomMax.x); text += ' ';
    appendFloat(text, map.roomMax.y); text += ' ';
    appendFloat(text, map.roomMax.z); text += "\n\n";

    text += "# Environment\n";
    text += "settings ambient ";
    appendFloat(text, map.env.ambientColor.r); text += ' ';
    appendFloat(text, map.env.ambientColor.g); text += ' ';
    appendFloat(text, map.env.ambientColor.b); text += ' ';
    appendFloat(text, map.env.ambientIntensity); text += '\n';
    text += "settings fog ";
    appendFloat(text, map.env.fogColor.r); text += ' ';
    appendFloat(text, map.env.fogColor.g); text += ' ';
    appendFloat(text, map.env.fogColor.b); text += ' ';
    appendFloat(text, map.env.fogDensity); text += '\n';
    text += "settings exposure ";
    appendFloat(text, map.env.exposure); text += '\n';
    text += "settings bloom ";
    appendFloat(text, map.env.bloomStrength); text += ' ';
    appendFloat(text, map.env.bloomThreshold); text += "\n\n";

    text += "# Brush: min(xyz) max(xyz) face materials(+X -X +Y -Y +Z -Z) uvU uvV roughness solid\n";
    for (const Brush& b : map.brushes) {
        text += "brush ";
        appendFloat(text, b.min.x); text += ' ';
        appendFloat(text, b.min.y); text += ' ';
        appendFloat(text, b.min.z); text += ' ';
        appendFloat(text, b.max.x); text += ' ';
        appendFloat(text, b.max.y); text += ' ';
        appendFloat(text, b.max.z); text += ' ';
        for (int m : b.faceMaterials) {
            text += std::to_string(m); text += ' ';
        }
        appendFloat(text, b.uvScaleU); text += ' ';
        appendFloat(text, b.uvScaleV); text += ' ';
        appendFloat(text, b.roughness); text += ' ';
        text += b.solid ? '1' : '0';
        text += '\n';
    }

    if (!map.quads.empty()) {
        text += "\n# Quads: position edge1 edge2 material uvU uvV roughness emissive(rgb)\n";
        for (const MapQuad& q : map.quads) {
            text += "quad ";
            appendFloat(text, q.position.x); text += ' ';
            appendFloat(text, q.position.y); text += ' ';
            appendFloat(text, q.position.z); text += ' ';
            appendFloat(text, q.edge1.x); text += ' ';
            appendFloat(text, q.edge1.y); text += ' ';
            appendFloat(text, q.edge1.z); text += ' ';
            appendFloat(text, q.edge2.x); text += ' ';
            appendFloat(text, q.edge2.y); text += ' ';
            appendFloat(text, q.edge2.z); text += ' ';
            text += std::to_string(q.materialId); text += ' ';
            appendFloat(text, q.uvScaleU); text += ' ';
            appendFloat(text, q.uvScaleV); text += ' ';
            appendFloat(text, q.roughness); text += ' ';
            appendFloat(text, q.emissive.x); text += ' ';
            appendFloat(text, q.emissive.y); text += ' ';
            appendFloat(text, q.emissive.z); text += '\n';
        }
    }

    text += "\n# Lights\n";
    for (const LightDef& l : map.lights) {
        if (l.type == LightType::Point) {
            text += "light point ";
            appendFloat(text, l.position.x); text += ' ';
            appendFloat(text, l.position.y); text += ' ';
            appendFloat(text, l.position.z); text += ' ';
            appendFloat(text, l.color.r); text += ' ';
            appendFloat(text, l.color.g); text += ' ';
            appendFloat(text, l.color.b); text += ' ';
            appendFloat(text, l.intensity); text += ' ';
            appendFloat(text, l.radius); text += ' ';
            appendFloat(text, l.range); text += ' ';
            appendFloat(text, l.softness); text += ' ';
            text += l.castsShadow ? '1' : '0'; text += ' ';
            text += l.flicker ? '1' : '0';
        } else if (l.type == LightType::Spot) {
            text += "light spot ";
            appendFloat(text, l.position.x); text += ' ';
            appendFloat(text, l.position.y); text += ' ';
            appendFloat(text, l.position.z); text += ' ';
            appendFloat(text, l.direction.x); text += ' ';
            appendFloat(text, l.direction.y); text += ' ';
            appendFloat(text, l.direction.z); text += ' ';
            appendFloat(text, l.color.r); text += ' ';
            appendFloat(text, l.color.g); text += ' ';
            appendFloat(text, l.color.b); text += ' ';
            appendFloat(text, l.intensity); text += ' ';
            appendFloat(text, l.radius); text += ' ';
            appendFloat(text, l.innerConeDeg); text += ' ';
            appendFloat(text, l.outerConeDeg); text += ' ';
            appendFloat(text, l.range); text += ' ';
            appendFloat(text, l.softness); text += ' ';
            text += l.castsShadow ? '1' : '0'; text += ' ';
            text += l.flicker ? '1' : '0';
        } else {
            text += "light sun ";
            appendFloat(text, l.direction.x); text += ' ';
            appendFloat(text, l.direction.y); text += ' ';
            appendFloat(text, l.direction.z); text += ' ';
            appendFloat(text, l.color.r); text += ' ';
            appendFloat(text, l.color.g); text += ' ';
            appendFloat(text, l.color.b); text += ' ';
            appendFloat(text, l.intensity); text += ' ';
            appendFloat(text, l.softness); text += ' ';
            text += l.castsShadow ? '1' : '0'; text += ' ';
            text += l.flicker ? '1' : '0';
        }
        text += '\n';
    }

    text += "\nspawn ";
    appendFloat(text, map.playerSpawn.x); text += ' ';
    appendFloat(text, map.playerSpawn.y); text += ' ';
    appendFloat(text, map.playerSpawn.z); text += ' ';
    appendFloat(text, map.playerYaw); text += '\n';

    out << text;
    if (!out.good()) {
        fprintf(stderr, "rtmap: write error on '%s'\n", path.c_str());
        return false;
    }
    return true;
}

bool MapFile::load(const std::string& path, MapData& outMap) {
    std::ifstream in(path);
    if (!in) {
        fprintf(stderr, "rtmap: cannot open '%s'\n", path.c_str());
        return false;
    }

    MapData map;
    int version = 0;
    bool sawRoom = false;
    std::string line;
    int lineNo = 0;

    while (std::getline(in, line)) {
        lineNo++;
        std::vector<std::string> tokens = tokenize(line);
        if (tokens.empty()) continue;

        const std::string& key = tokens[0];

        if (version == 0) {
            if (key != "rtmap" || tokens.size() != 2) {
                fprintf(stderr, "rtmap: %s: line %d: expected 'rtmap <version>' header\n",
                        path.c_str(), lineNo);
                return false;
            }
            float v = 0.0f;
            if (!parseFloat(tokens[1], &v, lineNo)) return false;
            version = static_cast<int>(v);
            if (version != 1 && version != 2) {
                fprintf(stderr, "rtmap: %s: unsupported version %d\n",
                        path.c_str(), version);
                return false;
            }
            continue;
        }

        if (key == "room") {
            float v[6];
            if (!parseFloats(tokens, 1, v, 6, lineNo)) return false;
            map.roomMin = glm::vec3(v[0], v[1], v[2]);
            map.roomMax = glm::vec3(v[3], v[4], v[5]);
            if (map.roomMin.x >= map.roomMax.x || map.roomMin.y >= map.roomMax.y ||
                map.roomMin.z >= map.roomMax.z) {
                fprintf(stderr, "rtmap: line %d: room min must be less than max\n", lineNo);
                return false;
            }
            sawRoom = true;
        } else if (key == "settings") {
            if (tokens.size() < 3) {
                fprintf(stderr, "rtmap: line %d: settings needs a name and values\n", lineNo);
                return false;
            }
            const std::string& name = tokens[1];
            if (name == "ambient") {
                float v[4];
                if (!parseFloats(tokens, 2, v, 4, lineNo)) return false;
                map.env.ambientColor = glm::vec3(v[0], v[1], v[2]);
                map.env.ambientIntensity = std::max(0.0f, v[3]);
            } else if (name == "fog") {
                float v[4];
                if (!parseFloats(tokens, 2, v, 4, lineNo)) return false;
                map.env.fogColor = glm::vec3(v[0], v[1], v[2]);
                map.env.fogDensity = std::max(0.0f, v[3]);
            } else if (name == "exposure") {
                float v[1];
                if (!parseFloats(tokens, 2, v, 1, lineNo)) return false;
                map.env.exposure = std::max(0.01f, v[0]);
            } else if (name == "bloom") {
                float v[2];
                if (!parseFloats(tokens, 2, v, 2, lineNo)) return false;
                map.env.bloomStrength = std::max(0.0f, v[0]);
                map.env.bloomThreshold = std::max(0.0f, v[1]);
            } else {
                fprintf(stderr, "rtmap: line %d: unknown setting '%s'\n",
                        lineNo, name.c_str());
                return false;
            }
        } else if (key == "brush") {
            Brush b;
            if (version >= 2 && tokens.size() >= 16) {
                // min(3) max(3) faces(6) uv(2) roughness solid
                float v[15];
                if (!parseFloats(tokens, 1, v, 15, lineNo)) return false;
                b.min = glm::vec3(v[0], v[1], v[2]);
                b.max = glm::vec3(v[3], v[4], v[5]);
                for (int i = 0; i < 6; i++) {
                    b.faceMaterials[i] = static_cast<int>(v[6 + i]);
                }
                b.uvScaleU = v[12];
                b.uvScaleV = v[13];
                b.roughness = v[14];
                if (!parseBool(tokens, 16, &b.solid, lineNo)) return false;
            } else {
                // v1: min(3) max(3) material uv(2) [roughness]
                float v[9];
                if (!parseFloats(tokens, 1, v, 9, lineNo)) return false;
                b.min = glm::vec3(v[0], v[1], v[2]);
                b.max = glm::vec3(v[3], v[4], v[5]);
                b.setMaterial(static_cast<int>(v[6]));
                b.uvScaleU = v[7];
                b.uvScaleV = v[8];
                if (!parseOptionalFloat(tokens, 10, &b.roughness, lineNo)) return false;
            }
            if (!validateBrush(b, lineNo)) return false;
            map.brushes.push_back(b);
        } else if (key == "quad") {
            float v[13];
            if (!parseFloats(tokens, 1, v, 13, lineNo)) return false;
            MapQuad q;
            q.position = glm::vec3(v[0], v[1], v[2]);
            q.edge1 = glm::vec3(v[3], v[4], v[5]);
            q.edge2 = glm::vec3(v[6], v[7], v[8]);
            q.materialId = static_cast<int>(v[9]);
            q.uvScaleU = v[10];
            q.uvScaleV = v[11];
            q.roughness = v[12];
            if (tokens.size() >= 17) {
                float e[3];
                if (!parseFloats(tokens, 14, e, 3, lineNo)) return false;
                q.emissive = glm::vec3(e[0], e[1], e[2]);
            }
            if (!validateQuad(q, lineNo)) return false;
            map.quads.push_back(q);
        } else if (key == "light") {
            LightDef l;
            if (version >= 2 && tokens.size() >= 2 &&
                (tokens[1] == "point" || tokens[1] == "spot" || tokens[1] == "sun")) {
                if (!parseLightV2(tokens, l, lineNo)) return false;
            } else {
                // v1: x y z r g b intensity [radius]
                float v[7];
                if (!parseFloats(tokens, 1, v, 7, lineNo)) return false;
                l.position = glm::vec3(v[0], v[1], v[2]);
                l.color = glm::vec3(v[3], v[4], v[5]);
                l.intensity = v[6];
                if (!parseOptionalFloat(tokens, 8, &l.radius, lineNo)) return false;
            }
            if (!validateLight(l, lineNo)) return false;
            map.lights.push_back(l);
        } else if (key == "spawn") {
            float v[4];
            if (!parseFloats(tokens, 1, v, 4, lineNo)) return false;
            map.playerSpawn = glm::vec3(v[0], v[1], v[2]);
            map.playerYaw = v[3];
        } else {
            fprintf(stderr, "rtmap: line %d: unknown keyword '%s'\n",
                    lineNo, key.c_str());
            return false;
        }
    }

    if (version == 0) {
        fprintf(stderr, "rtmap: %s: missing 'rtmap <version>' header\n", path.c_str());
        return false;
    }
    if (!sawRoom) {
        fprintf(stderr, "rtmap: %s: missing 'room' definition\n", path.c_str());
        return false;
    }

    outMap = map;
    return true;
}
