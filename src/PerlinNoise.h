#pragma once

#include <cstdint>
#include <vector>

class PerlinNoise {
public:
    PerlinNoise();

    float noise(float x, float y, float z) const;
    float fBm(float x, float y, float z, int octaves = 6,
              float lacunarity = 2.0f, float persistence = 0.5f) const;

private:
    static float grad(int hash, float x, float y, float z);
    static float fade(float t);
    static float lerp(float a, float b, float t);

    int m_perm[512];
};

struct TextureGenerator {
    static std::vector<uint8_t> generateConcrete(int size = 256);
    static std::vector<uint8_t> generateMetalFloor(int size = 256);
    static std::vector<uint8_t> generateCeiling(int size = 256);
    static std::vector<uint8_t> generatePillarMetal(int size = 256);
    static std::vector<uint8_t> generateAccent(int size = 256);
};
