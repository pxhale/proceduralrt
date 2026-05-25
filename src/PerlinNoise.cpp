#include "PerlinNoise.h"
#include <cmath>
#include <algorithm>
#include <cstring>

static int permInit[256] = {
    151,160,137,91,90,15,131,13,201,95,96,53,194,233,7,225,140,36,103,30,69,
    142,8,99,37,240,21,10,23,190,6,148,247,120,234,75,0,26,197,62,94,252,219,
    203,117,35,11,32,57,177,33,88,237,149,56,87,174,20,125,136,171,168,68,175,
    74,165,71,134,139,48,27,166,77,146,158,231,83,111,229,122,60,211,133,230,
    220,105,92,41,55,46,245,40,244,102,143,54,65,25,63,161,1,216,80,73,209,76,
    132,187,208,89,18,169,200,196,135,130,116,188,159,86,164,100,109,198,173,
    186,3,64,52,217,226,250,124,123,5,202,38,147,118,126,255,82,85,212,207,206,
    59,227,47,16,58,17,182,189,28,42,223,183,170,213,119,248,152,2,44,154,163,
    70,221,153,101,155,167,43,172,9,129,22,39,253,19,98,108,110,79,113,224,232,
    178,185,112,104,218,246,97,228,251,34,242,193,238,210,144,12,191,179,162,
    241,81,51,145,235,249,14,239,107,49,192,214,31,181,199,106,157,184,84,204,
    176,115,121,50,45,127,4,150,254,138,236,205,93,222,114,67,29,24,72,243,141,
    128,195,78,66,215,61,156,180
};

PerlinNoise::PerlinNoise() {
    for (int i = 0; i < 256; i++) {
        m_perm[i] = permInit[i];
        m_perm[i + 256] = permInit[i];
    }
}

float PerlinNoise::fade(float t) {
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

float PerlinNoise::lerp(float a, float b, float t) {
    return a + t * (b - a);
}

float PerlinNoise::grad(int hash, float x, float y, float z) {
    int h = hash & 15;
    float u = h < 8 ? x : y;
    float v = h < 4 ? y : (h == 12 || h == 14 ? x : z);
    return ((h & 1) == 0 ? u : -u) + ((h & 2) == 0 ? v : -v);
}

float PerlinNoise::noise(float x, float y, float z) const {
    int X = static_cast<int>(std::floor(x)) & 255;
    int Y = static_cast<int>(std::floor(y)) & 255;
    int Z = static_cast<int>(std::floor(z)) & 255;

    x -= std::floor(x);
    y -= std::floor(y);
    z -= std::floor(z);

    float u = fade(x);
    float v = fade(y);
    float w = fade(z);

    int A  = m_perm[X] + Y;
    int AA = m_perm[A] + Z;
    int AB = m_perm[A + 1] + Z;
    int B  = m_perm[X + 1] + Y;
    int BA = m_perm[B] + Z;
    int BB = m_perm[B + 1] + Z;

    float p1 = grad(m_perm[AA], x, y, z);
    float p2 = grad(m_perm[BA], x - 1, y, z);
    float p3 = grad(m_perm[AB], x, y - 1, z);
    float p4 = grad(m_perm[BB], x - 1, y - 1, z);
    float p5 = grad(m_perm[AA + 1], x, y, z - 1);
    float p6 = grad(m_perm[BA + 1], x - 1, y, z - 1);
    float p7 = grad(m_perm[AB + 1], x, y - 1, z - 1);
    float p8 = grad(m_perm[BB + 1], x - 1, y - 1, z - 1);

    float l1 = lerp(p1, p2, u);
    float l2 = lerp(p3, p4, u);
    float l3 = lerp(p5, p6, u);
    float l4 = lerp(p7, p8, u);

    float l5 = lerp(l1, l2, v);
    float l6 = lerp(l3, l4, v);

    return lerp(l5, l6, w);
}

float PerlinNoise::fBm(float x, float y, float z, int octaves,
                       float lacunarity, float persistence) const {
    float value = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f;
    float maxVal = 0.0f;

    for (int i = 0; i < octaves; i++) {
        value += amplitude * noise(x * frequency, y * frequency, z * frequency);
        maxVal += amplitude;
        amplitude *= persistence;
        frequency *= lacunarity;
    }

    return value / maxVal;
}

static uint8_t clampByte(float v) {
    if (v < 0.0f) return 0;
    if (v > 1.0f) return 255;
    return static_cast<uint8_t>(v * 255.0f);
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
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float n = pn.fBm(x * 0.03f, y * 0.03f, 2.0f, 5);
            n = n * 0.5f + 0.5f;

            float v = 0.03f + n * 0.06f;
            float r = v + 0.005f;
            float g = v + 0.005f;
            float b = v + 0.015f;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(r);
            pixels[idx + 1] = clampByte(g);
            pixels[idx + 2] = clampByte(b);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generatePillarMetal(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float n = pn.fBm(x * 0.05f, y * 0.05f, 3.0f, 5);
            float n2 = pn.noise(x * 0.15f + 20.0f, y * 0.15f, 7.0f);
            n = n * 0.5f + 0.5f;
            n2 = n2 * 0.5f + 0.5f;

            float base = 0.06f + n * 0.20f;
            float r = base + n2 * 0.10f;
            float g = base + n2 * 0.04f;
            float b = base - n2 * 0.02f;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(r);
            pixels[idx + 1] = clampByte(g);
            pixels[idx + 2] = clampByte(b);
        }
    }
    return pixels;
}

std::vector<uint8_t> TextureGenerator::generateAccent(int size) {
    PerlinNoise pn;
    std::vector<uint8_t> pixels(size * size * 3);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float n = pn.noise(x * 0.05f, y * 0.05f, 9.0f);
            float n2 = pn.fBm(x * 0.03f + 30.0f, y * 0.03f + 30.0f, 0.0f, 3);
            n = n * 0.5f + 0.5f;
            n2 = n2 * 0.5f + 0.5f;

            float r = 0.15f + n2 * 0.10f + n * 0.05f;
            float g = 0.05f + n2 * 0.03f;
            float b = 0.03f + n2 * 0.02f;

            int idx = (y * size + x) * 3;
            pixels[idx + 0] = clampByte(r);
            pixels[idx + 1] = clampByte(g);
            pixels[idx + 2] = clampByte(b);
        }
    }
    return pixels;
}
