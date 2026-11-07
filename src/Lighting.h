#pragma once

#include <glm/glm.hpp>

// Shared lighting constants and defaults used by the scene setup (Scene.cpp)
// and the renderer tunables (Renderer.h). Values that only exist inside the
// embedded compute shader live next to it in Renderer.cpp.
namespace Lighting {

// Surface material defaults
inline constexpr float kDefaultRoughness = 0.7f;
inline constexpr float kDefaultLightRadius = 0.3f;

// Renderer defaults
inline constexpr float kFovDeg = 85.0f;
inline constexpr float kDefaultExposure = 1.0f;
inline constexpr float kDefaultAmbientIntensity = 0.10f;
inline const     glm::vec3 kDefaultAmbientColor(0.07f, 0.08f, 0.11f);
inline const     glm::vec3 kDefaultFlashlightColor(0.95f, 0.85f, 0.65f);
inline constexpr float kDefaultFlashlightIntensity = 90.0f;
inline constexpr float kDefaultFlashlightConeDeg = 55.0f;
inline constexpr float kFlashlightInnerConeScale = 0.8f; // inner angle = outer * scale

} // namespace Lighting
