#pragma once

#include <cstdint>
#include <vector>

// Number of texture-array layers / material ids. Single source of truth for
// the renderer, the .rtmap format and the editor's material cycling.
inline constexpr int kNumMaterials = 11;

// Procedural material textures. Each generator returns size*size*3 RGB8 bytes
// and fills one layer of the renderer's texture array. The order here must
// match the material ids used by Level (Scene.cpp) and the material table in
// Renderer.cpp (kNumMaterials / MAX_MATERIALS in the compute shader).
struct TextureGenerator {
    static std::vector<uint8_t> generateConcrete(int size = 256);     // 0: mottled concrete walls
    static std::vector<uint8_t> generateMetalFloor(int size = 256);   // 1: dark steel floor plates
    static std::vector<uint8_t> generateCeiling(int size = 256);      // 2: dark acoustic ceiling tiles
    static std::vector<uint8_t> generateBrushedMetal(int size = 256); // 3: brushed steel panels + rivets
    static std::vector<uint8_t> generateAccent(int size = 256);       // 4: worn painted metal (crates)
    static std::vector<uint8_t> generateRustedMetal(int size = 256);  // 5: oxidized steel
    static std::vector<uint8_t> generateBrick(int size = 256);        // 6: staggered brick + mortar
    static std::vector<uint8_t> generateWood(int size = 256);         // 7: wooden planks + knots
    static std::vector<uint8_t> generateHazardStripe(int size = 256); // 8: yellow/black warning stripes
    static std::vector<uint8_t> generateSteelPanel(int size = 256);   // 9: riveted steel plates
    static std::vector<uint8_t> generateLightPanel(int size = 256);   // 10: emissive light diffuser
};
