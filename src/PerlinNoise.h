#pragma once

#include <cstdint>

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
