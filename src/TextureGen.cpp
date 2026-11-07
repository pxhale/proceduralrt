#include "TextureGen.h"
#include "PerlinNoise.h"

#include <algorithm>
#include <cmath>

static uint8_t clampByte(float v) {
    if (v < 0.0f) return 0;
    if (v > 1.0f) return 255;
    return static_cast<uint8_t>(v * 255.0f);
}

// Per-tile/per-brick pseudorandom value in [0,1] from integer coordinates.
static float hashIds(int x, int y) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u +
                 static_cast<uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xFFFFFFu) / 16777215.0f;
}

// Distance in pixels from (x,y) to the nearest line of a grid with the given
// spacing (lines pass through 0, spacing, 2*spacing, ...).
static float distToGridLine(float x, float y, float spacing) {
    float gx = std::fmod(x, spacing);
    float gy = std::fmod(y, spacing);
    return std::min(std::min(gx, spacing - gx), std::min(gy, spacing - gy));
}

// Distance in pixels from (x,y) to the nearest grid intersection.
static float distToGridPoint(float x, float y, float spacing) {
    float gx = std::fmod(x, spacing);
    float gy = std::fmod(y, spacing);
    gx = std::min(gx, spacing - gx);
    gy = std::min(gy, spacing - gy);
    return std::sqrt(gx * gx + gy * gy);
}

// Smooth [0,1] bump centered on grid intersections: 1 at the point, 0 past r.
static float rivetMask(float x, float y, float spacing, float r) {
    float d = distToGridPoint(x, y, spacing);
    if (d >= r) return 0.0f;
    float t = 1.0f - d / r;
    return t * t * (3.0f - 2.0f * t);
}

std::vector<uint8_t> TextureGenerator::generateConcrete(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float n = pn.fBm(x * 0.04f, y * 0.04f, 0.5f, 6);
            float n2 = pn.fBm(x * 0.08f + 10.0f, y * 0.08f + 10.0f, 0.5f, 3);
            n = n * 0.5f + 0.5f;
            n2 = n2 * 0.5f + 0.5f;

            float base = 0.10f + n * 0.18f;
            float r = base + n2 * 0.06f;
            float g = base + n2 * 0.03f - 0.01f;
            float b = base - 0.02f;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(r);
            pixels[idx + 1] = clampByte(g);
            pixels[idx + 2] = clampByte(b);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generateMetalFloor(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    int gridSize = 32;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float n = pn.fBm(x * 0.06f, y * 0.06f, 1.0f, 4);
            float n2 = pn.noise(x * 0.12f, y * 0.12f, 5.0f);
            n = n * 0.5f + 0.5f;
            n2 = n2 * 0.5f + 0.5f;

            int gx = x % gridSize;
            int gy = y % gridSize;
            float gridLine = 1.0f;
            float gw = 1.5f;
            if (gx < gw || gy < gw || gx >= gridSize - gw || gy >= gridSize - gw) {
                gridLine = 0.6f + n2 * 0.2f;
            }

            float v = n * 0.15f + 0.08f;
            float r = (v + 0.02f) * gridLine;
            float g = (v + 0.04f) * gridLine;
            float b = (v + 0.06f) * gridLine;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(r);
            pixels[idx + 1] = clampByte(g);
            pixels[idx + 2] = clampByte(b);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generateCeiling(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    const float tile = size / 2.0f;      // 2x2 acoustic tiles per texture
    const float seamW = 2.0f;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float n = pn.fBm(x * 0.06f, y * 0.06f, 2.0f, 3);
            n = n * 0.5f + 0.5f;

            // Slight per-tile tone variation
            int tx = static_cast<int>(std::floor(x / tile));
            int ty = static_cast<int>(std::floor(y / tile));
            float tone = 0.94f + hashIds(tx, ty) * 0.12f;

            float v = 0.045f + n * 0.018f;

            // Dark grout seams between tiles
            float seam = std::max(0.0f, 1.0f - distToGridLine(x + 0.5f, y + 0.5f, tile) / seamW);
            v *= 1.0f - seam * 0.65f;

            // Restrained pinhole perforation grid (acoustic tiles)
            float fx = std::fmod(x + 0.5f, 8.0f) - 4.0f;
            float fy = std::fmod(y + 0.5f, 8.0f) - 4.0f;
            if (fx * fx + fy * fy < 1.2f) v *= 0.65f;

            float r = (v + 0.003f) * tone;
            float g = (v + 0.004f) * tone;
            float b = (v + 0.010f) * tone;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(r);
            pixels[idx + 1] = clampByte(g);
            pixels[idx + 2] = clampByte(b);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generateBrushedMetal(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    const float plate = size / 2.0f;     // two panels per texture
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            // Anisotropic streaks: slow along U, fast along V
            float streak = pn.fBm(x * 0.02f, y * 0.18f, 3.0f, 4);
            streak = streak * 0.5f + 0.5f;
            float grime = pn.fBm(x * 0.03f + 5.0f, y * 0.03f + 5.0f, 8.0f, 3);
            grime = grime * 0.5f + 0.5f;

            float base = 0.17f + streak * 0.10f;
            base *= 0.85f + grime * 0.25f;

            // Panel seam: dark groove with a bright lip just inside it
            float dSeam = std::fabs(std::fmod(x + 0.5f, plate) - plate * 0.5f);
            float seam = std::max(0.0f, 1.0f - std::fabs(dSeam - plate * 0.5f) / 2.5f);
            float groove = std::max(0.0f, 1.0f - std::fabs(dSeam - plate * 0.5f) / 1.5f);
            base *= 1.0f - groove * 0.75f;
            base += seam * 0.05f;

            // Rivets running along the seam
            float rivet = rivetMask(x + 0.5f, y + 0.5f, plate * 0.25f, 3.5f);
            if (std::fabs(std::fmod(x + 0.5f, plate) - plate * 0.5f) > 4.0f) {
                rivet = 0.0f;  // only near the seam line
            }
            base += rivet * 0.10f;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(base * 0.95f);
            pixels[idx + 1] = clampByte(base * 0.98f);
            pixels[idx + 2] = clampByte(base * 1.05f);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generateAccent(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    const float panel = size / 2.0f;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float n = pn.noise(x * 0.05f, y * 0.05f, 9.0f);
            float n2 = pn.fBm(x * 0.03f + 30.0f, y * 0.03f + 30.0f, 0.0f, 3);
            n = n * 0.5f + 0.5f;
            n2 = n2 * 0.5f + 0.5f;

            float r = 0.15f + n2 * 0.10f + n * 0.05f;
            float g = 0.05f + n2 * 0.03f;
            float b = 0.03f + n2 * 0.02f;

            // Wear along panel borders: paint rubs off near the seams,
            // revealing darker bare metal underneath.
            float dEdge = distToGridLine(x + 0.5f, y + 0.5f, panel);
            float wear = std::max(0.0f, 1.0f - dEdge / 10.0f);
            wear *= 0.6f + 0.4f * n;
            r = r * (1.0f - wear) + 0.06f * wear;
            g = g * (1.0f - wear) + 0.06f * wear;
            b = b * (1.0f - wear) + 0.07f * wear;

            // Thin bright scratches
            float sc = pn.fBm(x * 0.5f + 60.0f, y * 0.02f, 4.0f, 3);
            if (sc > 0.34f) {
                float s = (sc - 0.34f) * 6.0f;
                r += 0.10f * s;
                g += 0.10f * s;
                b += 0.11f * s;
            }

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(r);
            pixels[idx + 1] = clampByte(g);
            pixels[idx + 2] = clampByte(b);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generateRustedMetal(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            // Blotchy oxidation mask
            float blot = pn.fBm(x * 0.035f, y * 0.035f, 12.0f, 5);
            float fine = pn.fBm(x * 0.25f, y * 0.25f, 15.0f, 3);
            blot = blot * 0.5f + 0.5f;
            fine = fine * 0.5f + 0.5f;

            float rust = std::min(1.0f, std::max(0.0f, (blot - 0.35f) * 2.6f));
            rust *= 0.65f + 0.35f * fine;

            // Rust palette: orange-brown fading to dark brown
            float rr = 0.30f + fine * 0.16f;
            float rg = 0.12f + fine * 0.06f;
            float rb = 0.05f + fine * 0.02f;

            // Base steel
            float br = 0.10f, bg = 0.11f, bb = 0.13f;

            float r = br * (1.0f - rust) + rr * rust;
            float g = bg * (1.0f - rust) + rg * rust;
            float b = bb * (1.0f - rust) + rb * rust;

            // Pitting in the rusted areas
            float pit = pn.noise(x * 0.7f, y * 0.7f, 21.0f) * 0.5f + 0.5f;
            float pitMul = 1.0f - rust * (1.0f - pit) * 0.45f;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(r * pitMul);
            pixels[idx + 1] = clampByte(g * pitMul);
            pixels[idx + 2] = clampByte(b * pitMul);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generateBrick(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    const int rows = 16;                // brick courses per texture
    const float brickH = static_cast<float>(size) / rows;
    const float brickW = static_cast<float>(size) / 8.0f;  // 8 bricks per row
    const float mortar = 2.5f;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float fx = static_cast<float>(x) + 0.5f;
            float fy = static_cast<float>(y) + 0.5f;

            int row = static_cast<int>(std::floor(fy / brickH));
            float rowOff = (row & 1) ? brickW * 0.5f : 0.0f;
            int col = static_cast<int>(std::floor((fx + rowOff) / brickW));

            // Distance to mortar joints inside this brick
            float lx = std::fmod(fx + rowOff, brickW);
            float ly = std::fmod(fy, brickH);
            float dJoint = std::min(std::min(lx, brickW - lx) * 0.5f,
                                    std::min(ly, brickH - ly));

            float h = hashIds(col, row);
            float n = pn.fBm(x * 0.06f + h * 40.0f, y * 0.06f, 18.0f, 4);
            n = n * 0.5f + 0.5f;
            float grime = pn.fBm(x * 0.02f, y * 0.02f, 25.0f, 3) * 0.5f + 0.5f;

            // Brick color: reddish, per-brick hue/lightness variation
            float tint = 0.75f + h * 0.45f;
            float r = (0.24f + n * 0.10f) * tint;
            float g = (0.09f + n * 0.05f) * tint * (0.9f + h * 0.2f);
            float b = (0.06f + n * 0.03f) * tint;

            // Mortar: lighter grey, slightly recessed (darker right at joint)
            if (dJoint < mortar + 1.0f) {
                float m = std::max(0.0f, 1.0f - dJoint / (mortar + 1.0f));
                float mr = 0.20f + n * 0.05f;
                float mg = 0.19f + n * 0.05f;
                float mb = 0.18f + n * 0.05f;
                float darken = dJoint < mortar ? 0.55f + dJoint / mortar * 0.25f : 1.0f;
                r = r * (1.0f - m) + mr * m * darken;
                g = g * (1.0f - m) + mg * m * darken;
                b = b * (1.0f - m) + mb * m * darken;
            }

            // Ambient grime streaks
            float gm = 0.75f + grime * 0.35f;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(r * gm);
            pixels[idx + 1] = clampByte(g * gm);
            pixels[idx + 2] = clampByte(b * gm);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generateWood(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    const float planks = 4.0f;          // planks across the texture
    const float plankW = size / planks;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float fx = static_cast<float>(x) + 0.5f;
            float fy = static_cast<float>(y) + 0.5f;

            int plank = static_cast<int>(std::floor(fx / plankW));
            float ph = hashIds(plank, 3);

            // Grain stretched along V: fast variation across the plank
            float grain = pn.fBm(fx * 0.55f + ph * 50.0f, fy * 0.035f, 27.0f, 4);
            float rings = std::sin(fx * 0.45f + grain * 9.0f + ph * 20.0f) * 0.5f + 0.5f;

            // One knot per plank at a hashed spot
            float kx = (ph * 0.6f + 0.2f) * plankW;
            float ky = (hashIds(plank, 7) * 0.7f + 0.15f) * size;
            float kdx = fx - kx;
            float kdy = (fy - ky) * 0.35f;
            float kd = std::sqrt(kdx * kdx + kdy * kdy);
            float knotFade = std::max(0.0f, 1.0f - kd / (plankW * 0.5f));
            float knot = (std::sin(kd * 0.9f) * 0.5f + 0.5f) * knotFade;

            float tone = 0.60f + ph * 0.35f;
            float v = (0.16f + rings * 0.14f + grain * 0.05f) * tone;
            v *= 1.0f - knot * 0.5f;

            // Plank seam: dark line with a lighter worn lip
            float lx = std::fmod(fx, plankW);
            float dSeam = std::min(lx, plankW - lx);
            if (dSeam < 1.5f) v *= 0.35f;
            else if (dSeam < 3.0f) v *= 1.15f;  // worn lip along the seam

            float r = v * 1.25f;
            float g = v * 0.85f;
            float b = v * 0.55f;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(r);
            pixels[idx + 1] = clampByte(g);
            pixels[idx + 2] = clampByte(b);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generateHazardStripe(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    const float period = size / 4.0f;   // 4 stripe pairs per texture
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float fx = static_cast<float>(x) + 0.5f;
            float fy = static_cast<float>(y) + 0.5f;

            // 45-degree bands
            float s = std::fmod(fx + fy, period) / period;
            bool yellow = s < 0.5f;

            float n = pn.fBm(x * 0.08f, y * 0.08f, 33.0f, 4) * 0.5f + 0.5f;
            float scuff = pn.fBm(x * 0.3f, y * 0.3f, 36.0f, 3) * 0.5f + 0.5f;

            float r, g, b;
            if (yellow) {
                r = 0.55f + n * 0.12f;
                g = 0.40f + n * 0.10f;
                b = 0.03f + n * 0.02f;
            } else {
                r = 0.035f + n * 0.02f;
                g = 0.033f + n * 0.02f;
                b = 0.032f + n * 0.02f;
            }

            // Scuffs reveal bare metal in thin scratches
            float sc = pn.fBm(x * 0.6f + 70.0f, y * 0.05f, 39.0f, 3);
            if (sc > 0.30f) {
                float m = std::min(1.0f, (sc - 0.30f) * 5.0f) * (0.5f + scuff * 0.5f);
                r = r * (1.0f - m) + 0.16f * m;
                g = g * (1.0f - m) + 0.16f * m;
                b = b * (1.0f - m) + 0.17f * m;
            }

            // Grime darkening
            float grime = 0.7f + scuff * 0.35f;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(r * grime);
            pixels[idx + 1] = clampByte(g * grime);
            pixels[idx + 2] = clampByte(b * grime);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generateLightPanel(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    const float panel = size / 2.0f;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float fx = static_cast<float>(x) + 0.5f;
            float fy = static_cast<float>(y) + 0.5f;
            float n = pn.fBm(fx * 0.035f, fy * 0.035f, 51.0f, 3) * 0.5f + 0.5f;
            float speck = hashIds(x / 3, y / 3) * 0.035f;
            float v = 0.74f + n * 0.08f + speck;

            // Subtle dark seams between the two diffuser panels.
            float d = distToGridLine(fx, fy, panel);
            if (d < 2.0f) v *= 0.72f;
            else if (d < 4.0f) v *= 0.96f;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(v * 0.97f);
            pixels[idx + 1] = clampByte(v * 1.00f);
            pixels[idx + 2] = clampByte(v * 1.06f);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generateSteelPanel(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    const float plate = size / 2.0f;     // 2x2 plates per texture
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float fx = static_cast<float>(x) + 0.5f;
            float fy = static_cast<float>(y) + 0.5f;

            float brush = pn.fBm(fx * 0.02f, fy * 0.35f, 44.0f, 3);
            float wear = pn.fBm(fx * 0.04f, fy * 0.04f, 47.0f, 4);
            brush = brush * 0.5f + 0.5f;
            wear = wear * 0.5f + 0.5f;

            float v = 0.13f + brush * 0.09f;
            v *= 0.85f + wear * 0.30f;

            // Wear along plate borders (UV distance to seam)
            float dSeam = distToGridLine(fx, fy, plate);
            float edgeWear = std::max(0.0f, 1.0f - dSeam / 12.0f);
            v *= 1.0f - edgeWear * 0.25f * wear;

            // Seams: dark groove + thin bright lip
            if (dSeam < 2.0f) {
                v *= 1.0f - (1.0f - dSeam / 2.0f) * 0.7f;
            } else if (dSeam < 3.5f) {
                v += 0.03f;
            }

            // Rivets at plate corners
            float rivet = rivetMask(fx, fy, plate, 4.5f);
            v += rivet * 0.08f;
            if (rivet > 0.6f) v += 0.04f;  // highlight on the rivet cap

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(v * 0.95f);
            pixels[idx + 1] = clampByte(v * 0.98f);
            pixels[idx + 2] = clampByte(v * 1.06f);
        }
    }
    return pixels;
}
