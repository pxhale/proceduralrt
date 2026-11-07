#include "Renderer.h"
#include "TextureGen.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

static const char* g_computeSrc = R"glsl(
#version 450 core

layout(local_size_x = 16, local_size_y = 16) in;

struct Plane {
    vec4 p;
    vec4 e1;
    vec4 e2;
    vec4 n;
    int matId;
    float uvScaleU;
    float uvScaleV;
    float roughness;
    vec4 emissive;
};

struct Light {
    vec4 posType;        // xyz position, w type (0 point, 1 spot, 2 sun)
    vec4 dirRange;       // xyz direction, w range (0 = unbounded)
    vec4 colorIntensity; // rgb color, a intensity
    vec4 cone;           // radius, cosInner, cosOuter, shadow softness
    vec4 flags;          // castShadow, flicker, enabled, pad
};

// Per-material parameters, uploaded from the CPU (std430, 32 bytes):
//   tint.rgb    albedo tint
//   tint.a      specular (highlight) strength
//   params.x    procedural normal strength
//   params.y    roughness (1 = rough/matte, 0 = glossy)
//   params.z    macro variation amount (breaks up texture tiling)
//   params.w    procedural detail mix (0 = pure texture, 1 = full pattern)
struct Material {
    vec4 tint;
    vec4 params;
};

const int MAX_MATERIALS = 11;

layout(std430, binding = 0) readonly buffer Geometry {
    Plane planes[];
} geo;

layout(std430, binding = 1) readonly buffer Lights {
    Light lights[];
} lts;

layout(std430, binding = 2) readonly buffer Materials {
    Material mats[];
} mtl;

layout(binding = 0) uniform sampler2DArray texArray;

uniform vec3 camPos;
uniform vec3 camFwd;
uniform vec3 camRight;
uniform vec3 camUp;
uniform float fovTan;
uniform float aspect;
uniform vec2 resolution;
uniform float texSize;
uniform int numPlanes;
uniform int numLights;
uniform float ambientIntensity;
uniform vec3 ambientColor;
uniform vec3 fogColor;
uniform float fogDensity;
uniform float time;
uniform bool flashlightOn;
uniform vec3 flashPos;
uniform vec3 flashDir;
uniform float flashConeCosInner;
uniform float flashConeCosOuter;
uniform vec3 flashColor;
uniform float flashIntensity;

layout(rgba16f, binding = 0) writeonly uniform image2D outImage;
layout(r32f, binding = 1) writeonly uniform image2D outDepth;

// ---------------------------------------------------------------------------
// Noise / hashing
// ---------------------------------------------------------------------------

vec3 hash33(vec3 p3) {
    p3 = fract(p3 * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yxz + 33.33);
    return fract((p3.xxy + p3.yxx) * p3.zyx) * 2.0 - 1.0;
}

float hash21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float gnoise(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(dot(hash33(i + vec3(0, 0, 0)), f - vec3(0, 0, 0)),
                       dot(hash33(i + vec3(1, 0, 0)), f - vec3(1, 0, 0)), u.x),
                   mix(dot(hash33(i + vec3(0, 1, 0)), f - vec3(0, 1, 0)),
                       dot(hash33(i + vec3(1, 1, 0)), f - vec3(1, 1, 0)), u.x), u.y),
               mix(mix(dot(hash33(i + vec3(0, 0, 1)), f - vec3(0, 0, 1)),
                       dot(hash33(i + vec3(1, 0, 1)), f - vec3(1, 0, 1)), u.x),
                   mix(dot(hash33(i + vec3(0, 1, 1)), f - vec3(0, 1, 1)),
                       dot(hash33(i + vec3(1, 1, 1)), f - vec3(1, 1, 1)), u.x), u.y), u.z);
}

float fbm3(vec3 p, int octaves) {
    float sum = 0.0;
    float amp = 0.5;
    float tot = 0.0;
    for (int i = 0; i < octaves; i++) {
        sum += amp * gnoise(p);
        tot += amp;
        amp *= 0.5;
        p *= 2.0;
    }
    return sum / tot;
}

float worley2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    float dmin = 1.0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 cell = vec2(float(x), float(y));
            vec2 o = hash33(vec3(i + cell, 0.0)).xy * 0.5 + 0.5;
            vec2 r = cell + o - f;
            dmin = min(dmin, dot(r, r));
        }
    }
    return sqrt(dmin);
}

// Per-pixel procedural detail evaluated in tile space (0..1 = one texture
// repeat). Returns an albedo multiplier and writes a height field used for
// normal mapping plus a roughness modulation.
vec3 proceduralDetail(int matId, vec2 uv, out float height, out float rough) {
    height = 0.5;
    rough = 0.5;
    vec3 m = vec3(1.0);

    if (matId == 0) {
        // Concrete: broad blotches + fine aggregate grain
        float blotch = fbm3(vec3(uv * 3.0, 4.0), 4) * 0.5 + 0.5;
        float grain = fbm3(vec3(uv * 90.0, 9.0), 3) * 0.5 + 0.5;
        m = mix(vec3(0.75, 0.76, 0.80), vec3(1.20, 1.19, 1.15), blotch);
        m *= 0.88 + 0.24 * grain;
        height = blotch * 0.6 + grain * 0.4;
        rough = 0.75 + 0.20 * grain;
    } else if (matId == 1) {
        // Metal floor: brushed streaks + grime patches
        float streak = fbm3(vec3(uv.x * 4.0, uv.y * 45.0, 2.0), 3) * 0.5 + 0.5;
        float grime = fbm3(vec3(uv * 5.0, 6.0), 3) * 0.5 + 0.5;
        m = mix(vec3(0.97), vec3(1.03), streak) * (0.92 + 0.13 * grime);
        height = streak * 0.35 + grime * 0.65;
        rough = 0.60 + 0.20 * grime;
    } else if (matId == 2) {
        // Ceiling tiles: grout grid + pinhole perforations
        vec2 tile = fract(uv * 2.0);
        vec2 gd = min(tile, 1.0 - tile);
        float grout = smoothstep(0.006, 0.020, min(gd.x, gd.y));
        vec2 ph = fract(uv * 40.0) - 0.5;
        float holes = smoothstep(0.18, 0.12, length(ph));
        m = mix(vec3(0.60), vec3(1.0), grout) * (1.0 - 0.30 * holes);
        height = grout * 0.7 + 0.3 * (fbm3(vec3(uv * 16.0, 3.0), 3) * 0.5 + 0.5);
        rough = 0.88;
    } else if (matId == 3) {
        // Brushed metal: anisotropic streaks stretched along U
        float streak = fbm3(vec3(uv.x * 2.0, uv.y * 52.0, 7.0), 4) * 0.5 + 0.5;
        m = mix(vec3(0.96), vec3(1.06), streak);
        height = streak * 0.5;
        rough = 0.46 + 0.18 * streak;
    } else if (matId == 4) {
        // Painted accent metal: chipped paint + scratches
        float chip = smoothstep(0.25, 0.05, worley2(uv * 8.0));
        float scratch = smoothstep(0.60, 0.72,
                                   fbm3(vec3(uv.x * 60.0, uv.y * 3.0, 11.0), 3) * 0.5 + 0.5);
        m = mix(vec3(1.0), vec3(1.5, 1.45, 1.4), chip);
        m *= 1.0 - scratch * 0.35;
        height = 1.0 - chip * 0.5 - scratch * 0.25;
        rough = 0.55 + 0.35 * chip;
    } else if (matId == 5) {
        // Rusted metal: worley rust blotches + oxidation grain
        float rust = smoothstep(0.55, 0.15, worley2(uv * 5.0));
        float grain = fbm3(vec3(uv * 60.0, 13.0), 3) * 0.5 + 0.5;
        m = mix(vec3(1.0), vec3(1.7, 1.0, 0.55) * (0.7 + 0.5 * grain), rust);
        height = mix(1.0, 0.45, rust) + grain * 0.2;
        rough = 0.9;
    } else if (matId == 6) {
        // Brick: staggered grid, recessed mortar joints, per-brick tint
        float row = floor(uv.y * 8.0);
        vec2 buv = vec2(uv.x * 4.0 + 0.5 * mod(row, 2.0), uv.y * 8.0);
        vec2 bf = fract(buv);
        vec2 bd = min(bf, 1.0 - bf);
        float joint = smoothstep(0.02, 0.07, min(bd.x * 0.6, bd.y));
        float id = hash21(vec2(floor(buv.x), row));
        m = mix(vec3(0.55, 0.55, 0.58),
                vec3(0.90 + 0.25 * id, 0.85 + 0.30 * id, 0.80 + 0.35 * id), joint);
        height = joint;
        rough = 0.85;
    } else if (matId == 7) {
        // Wood planks: grain stretched along V + plank seams along U
        float grain = fbm3(vec3(uv.x * 50.0, uv.y * 4.0, 17.0), 4) * 0.5 + 0.5;
        float pf = fract(uv.x * 4.0);
        float seam = smoothstep(0.0, 0.03, min(pf, 1.0 - pf));
        m = mix(vec3(0.75, 0.60, 0.45), vec3(1.35, 1.15, 0.95), grain)
            * mix(0.4, 1.0, seam);
        height = grain * 0.7 + seam * 0.3;
        rough = 0.60 + 0.25 * grain;
    } else if (matId == 8) {
        // Hazard stripes: 45-degree bands with scuffs
        float s = fract((uv.x + uv.y) * 4.0);
        float band = smoothstep(0.48, 0.52, s);
        float scuff = fbm3(vec3(uv * 20.0, 21.0), 3) * 0.5 + 0.5;
        vec3 stripeCol = mix(vec3(0.35, 0.33, 0.30), vec3(1.5, 1.3, 0.4), band);
        m = stripeCol * (0.75 + 0.45 * scuff);
        height = 0.5;
        rough = 0.55;
    } else {
        // Steel panel: plates, seams and rivets at the corners
        vec2 pf = fract(uv * 2.0);
        vec2 pd = min(pf, 1.0 - pf);
        float seam = smoothstep(0.008, 0.03, min(pd.x, pd.y));
        vec2 rp = fract(uv * 2.0 + 0.5) - 0.5;
        float rivet = smoothstep(0.055, 0.030, length(rp));
        float wear = fbm3(vec3(uv * 12.0, 27.0), 3) * 0.5 + 0.5;
        m = mix(vec3(0.6), vec3(1.05), seam) * (0.85 + 0.30 * wear);
        height = seam * 0.4 + rivet * 0.6 + wear * 0.1;
        rough = 0.5;
    }
    return m;
}

vec3 perturbNormal(vec3 n, vec3 T, vec3 B, int matId, vec2 uv, float strength) {
    const float e = 0.015;
    float h0, r0;
    float hU, rU;
    float hV, rV;
    proceduralDetail(matId, uv, h0, r0);
    proceduralDetail(matId, uv + vec2(e, 0.0), hU, rU);
    proceduralDetail(matId, uv + vec2(0.0, e), hV, rV);

    vec3 dp = T * ((h0 - hU) / e) + B * ((h0 - hV) / e);
    float glen = length(dp);
    if (glen > 3.0) dp *= 3.0 / glen;
    return normalize(n + dp * strength);
}

const float PI = 3.14159265359;
const float SHADOW_PENUMBRA = 10.0;
const int MAX_SHADOW_STEPS = 8;
const int AO_SAMPLES = 5;
const float AO_MAX_DIST = 3.0;

// ---------------------------------------------------------------------------
// RNG
// ---------------------------------------------------------------------------

uint g_rngState;

uint hashUint(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float rand() {
    g_rngState = g_rngState * 747796405u + 2891336453u;
    uint w = ((g_rngState >> ((g_rngState >> 28) + 4u)) ^ g_rngState) * 277803737u;
    return float((w >> 22) ^ w) * (1.0 / 4294967296.0);
}

float hashUintFloat(uint h) {
    return float(hashUint(h)) * (1.0 / 4294967296.0);
}

float flickerNoise(float t) {
    float i = floor(t);
    float f = fract(t);
    float a = hashUintFloat(uint(i) * 668265263u);
    float b = hashUintFloat((uint(i) + 1u) * 668265263u);
    float u = f * f * (3.0 - 2.0 * f);
    return mix(a, b, u) * 2.0 - 1.0;
}

// ---------------------------------------------------------------------------
// Intersection
// ---------------------------------------------------------------------------

bool intersectPlane(vec3 ro, vec3 rd, Plane pl, out float t, out vec2 uv) {
    float denom = dot(rd, pl.n.xyz);
    if (abs(denom) < 1e-7) return false;

    t = dot(pl.p.xyz - ro, pl.n.xyz) / denom;
    if (t < 0.001) return false;

    vec3 hp = ro + t * rd;
    vec3 lv = hp - pl.p.xyz;

    float lenU = length(pl.e1.xyz);
    float lenV = length(pl.e2.xyz);
    vec3 e1n = pl.e1.xyz / lenU;
    vec3 e2n = pl.e2.xyz / lenV;

    float u = dot(lv, e1n) / lenU;
    float v = dot(lv, e2n) / lenV;

    uv = vec2(u, v);
    return u >= -0.0001 && u <= 1.0001 && v >= -0.0001 && v <= 1.0001;
}

float closestHit(vec3 ro, vec3 rd, float tMin, float tMax, int skipIdx) {
    float best = tMax;
    for (int i = 0; i < numPlanes; i++) {
        if (i == skipIdx) continue;
        Plane sp = geo.planes[i];

        float denom = dot(rd, sp.n.xyz);
        if (abs(denom) < 1e-7) continue;

        float st = dot(sp.p.xyz - ro, sp.n.xyz) / denom;
        if (st <= tMin || st > best) continue;

        vec3 slv = ro + st * rd - sp.p.xyz;

        float lenU = length(sp.e1.xyz);
        float lenV = length(sp.e2.xyz);
        float u = dot(slv, sp.e1.xyz / lenU) / lenU;
        float v = dot(slv, sp.e2.xyz / lenV) / lenV;

        if (u >= -0.0001 && u <= 1.0001 && v >= -0.0001 && v <= 1.0001) {
            best = st;
        }
    }
    return best;
}

// IQ soft shadow: track min(k * h / t) over occluders and march past found
// occluders so stacked geometry accumulates correctly.
float softShadow(vec3 ro, vec3 rd, float maxDist, int skipIdx, float softness) {
    float k = SHADOW_PENUMBRA * max(softness, 0.05);
    float res = 1.0;
    float t = 0.005;
    for (int s = 0; s < MAX_SHADOW_STEPS; s++) {
        if (t >= maxDist) break;
        float h = closestHit(ro, rd, t, maxDist, skipIdx);
        if (h > maxDist) break;
        res = min(res, k * h / maxDist);
        if (res < 0.001) return 0.0;
        t = h + 0.01;
    }
    return clamp(res, 0.0, 1.0);
}

float ambientOcclusion(vec3 p, vec3 n, int skipIdx) {
    float occ = 0.0;
    for (int i = 0; i < AO_SAMPLES; i++) {
        float r1 = rand();
        float r2 = rand();
        float phi = 2.0 * PI * r1;
        float sr = sqrt(r2);

        vec3 t = normalize(abs(n.z) < 0.999
                   ? cross(n, vec3(0.0, 0.0, 1.0))
                   : cross(n, vec3(0.0, 1.0, 0.0)));
        vec3 b = cross(n, t);
        vec3 dir = normalize(t * (cos(phi) * sr) + b * (sin(phi) * sr)
                             + n * sqrt(max(0.0, 1.0 - r2)));

        float h = closestHit(p, dir, 0.01, AO_MAX_DIST, skipIdx);
        if (h < AO_MAX_DIST) occ += 1.0 - h / AO_MAX_DIST;
    }
    return clamp(1.0 - occ / float(AO_SAMPLES), 0.0, 1.0);
}

// ---------------------------------------------------------------------------
// BRDF
// ---------------------------------------------------------------------------

float D_GGX(float NoH, float a) {
    float a2 = a * a;
    float d = NoH * NoH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * d * d, 1e-7);
}

float G_Smith(float NoV, float NoL, float a) {
    float k = a * 0.5;
    float gv = NoV / (NoV * (1.0 - k) + k);
    float gl = NoL / (NoL * (1.0 - k) + k);
    return gv * gl;
}

vec3 F_Schlick(vec3 f0, float VoH) {
    return f0 + (vec3(1.0) - f0) * pow(1.0 - VoH, 5.0);
}

float lightAttenuation(float dist, float radius) {
    return 1.0 / max(dist * dist + radius * radius, 1e-4);
}

vec3 shadeLight(vec3 albedo, float rough, float specStrength, vec3 N, vec3 V,
                vec3 L, vec3 radiance) {
    float NoL = dot(N, L);
    if (NoL <= 0.0) return vec3(0.0);

    vec3 H = normalize(V + L);
    float NoV = max(dot(N, V), 1e-4);
    float NoH = max(dot(N, H), 0.0);
    float VoH = max(dot(V, H), 0.0);
    float a = max(rough * rough, 0.002);

    float D = D_GGX(NoH, a);
    float G = G_Smith(NoV, NoL, a);
    vec3 F = F_Schlick(vec3(0.04 + 0.30 * specStrength), VoH);
    vec3 spec = (D * G * F) / max(4.0 * NoV * NoL, 1e-6);
    vec3 diff = (vec3(1.0) - F) * albedo * (1.0 / PI);

    return (diff + spec) * radiance * NoL;
}

void main() {
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    ivec2 sz = imageSize(outImage);
    if (px.x >= sz.x || px.y >= sz.y) return;

    g_rngState = hashUint(uint(px.x) * 1973u + uint(px.y) * 9277u + 26699u) | 1u;

    float sx = float(px.x) / float(sz.x);
    float sy = float(px.y) / float(sz.y);

    vec2 ndc = vec2(sx * 2.0 - 1.0, sy * 2.0 - 1.0);
    ndc.x *= aspect * fovTan;
    ndc.y *= fovTan;

    vec3 rd = normalize(camFwd + ndc.x * camRight + ndc.y * camUp);

    float closestT = 1e20;
    int hitIdx = -1;
    vec2 hitUV;

    for (int i = 0; i < numPlanes; i++) {
        float t;
        vec2 uv;
        if (intersectPlane(camPos, rd, geo.planes[i], t, uv)) {
            if (t < closestT) {
                closestT = t;
                hitIdx = i;
                hitUV = uv;
            }
        }
    }

    vec3 color;

    if (hitIdx < 0) {
        color = vec3(0.004, 0.005, 0.009);
        imageStore(outDepth, px, vec4(1e20, 0.0, 0.0, 1.0));
    } else {
        Plane hit = geo.planes[hitIdx];
        vec3 hp = camPos + closestT * rd;

        int mid = clamp(hit.matId, 0, MAX_MATERIALS - 1);
        Material mat = mtl.mats[mid];

        vec2 tc = hitUV * vec2(hit.uvScaleU, hit.uvScaleV);

        // Compute the texture LOD manually: implicit derivatives do not exist
        // in compute shaders, so a plain texture() call would always hit mip 0
        // and alias badly at distance.
        float pixelWorld = 2.0 * closestT * fovTan / max(resolution.y, 1.0);
        float footprint = pixelWorld * max(hit.uvScaleU, hit.uvScaleV);
        float lod = clamp(log2(max(footprint * texSize, 1.0)), 0.0, 10.0);
        vec3 texColor = textureLod(texArray, vec3(tc, float(mid)), lod).rgb;

        // Fade the expensive per-pixel procedural layer out with distance.
        float detailFade = 1.0 - smoothstep(10.0, 45.0, closestT);

        float macro = fbm3(vec3(tc * 0.35, 3.0), 3);
        vec3 albedo = texColor * (vec3(1.0) + macro * mat.params.z);

        float patHeight;
        float patRough;
        vec3 patMul = proceduralDetail(mid, tc, patHeight, patRough);
        albedo *= mix(vec3(1.0), patMul, mat.params.w * detailFade);
        albedo *= mat.tint.rgb;

        vec3 n = normalize(hit.n.xyz);
        vec3 T = normalize(hit.e1.xyz - n * dot(n, hit.e1.xyz));
        vec3 B = normalize(cross(n, T));
        vec3 N = perturbNormal(n, T, B, mid, tc, mat.params.x * detailFade);

        vec3 V = normalize(camPos - hp);
        vec3 origin = hp + N * 0.01;

        float matRough = clamp(mat.params.y * (0.5 + patRough), 0.05, 1.0);
        float rough = clamp(0.5 * (hit.roughness + matRough), 0.03, 1.0);

        float ao = ambientOcclusion(origin, N, hitIdx);
        float hemi = N.y * 0.5 + 0.5;
        vec3 skyTint = vec3(0.75, 0.9, 1.25);
        vec3 groundTint = vec3(0.55, 0.5, 0.45);
        vec3 ambient = ambientColor * ambientIntensity
                       * mix(groundTint, skyTint, hemi) * ao;
        color = ambient * albedo;

        color += hit.emissive.rgb * albedo;

        for (int i = 0; i < numLights; i++) {
            Light lt = lts.lights[i];
            if (lt.flags.z < 0.5) continue;

            int type = int(lt.posType.w + 0.5);
            vec3 L;
            float atten;
            float maxDist;
            float softness = lt.cone.w;
            float spot = 1.0;

            if (type == 2) {
                L = normalize(-lt.dirRange.xyz);
                atten = lt.colorIntensity.a;
                maxDist = 500.0;
            } else {
                vec3 toLight = lt.posType.xyz - hp;
                float dist = length(toLight);
                if (dist < 1e-4) continue;
                L = toLight / dist;
                atten = lt.colorIntensity.a * lightAttenuation(dist, lt.cone.x);
                if (lt.dirRange.w > 0.0) {
                    float x = dist / lt.dirRange.w;
                    float window = clamp(1.0 - x * x * x * x, 0.0, 1.0);
                    atten *= window * window;
                }
                maxDist = dist;
                if (type == 1) {
                    vec3 fromLight = -L;
                    float cosAng = dot(fromLight, normalize(lt.dirRange.xyz));
                    spot = smoothstep(lt.cone.z, lt.cone.y, cosAng);
                    atten *= spot;
                }
            }

            if (atten <= 0.0) continue;
            if (dot(N, L) <= 0.0) continue;

            float sh = 1.0;
            if (lt.flags.x > 0.5) {
                sh = softShadow(origin, L, maxDist, hitIdx, softness);
                if (sh <= 0.0) continue;
            }

            float flick = 1.0;
            if (lt.flags.y > 0.5) {
                flick = 0.88 + 0.12 * flickerNoise(time * 11.0 + float(i) * 17.3);
            }

            color += shadeLight(albedo, rough, mat.tint.a, N, V, L,
                                lt.colorIntensity.rgb * atten * sh * flick);
        }

        if (flashlightOn) {
            vec3 Lv2 = flashPos - hp;
            float dist2 = length(Lv2);
            Lv2 /= max(dist2, 1e-4);

            float cosAng = dot(-Lv2, flashDir);
            if (cosAng > flashConeCosOuter && dot(N, Lv2) > 0.0) {
                float spot = smoothstep(flashConeCosOuter, flashConeCosInner, cosAng);
                float flicker = 1.0
                    + 0.06 * flickerNoise(time * 9.0)
                    + 0.025 * flickerNoise(time * 27.0 + 13.0);
                float atten2 = flashIntensity * flicker * lightAttenuation(dist2, 0.12);
                float sh2 = softShadow(origin, Lv2, dist2, hitIdx, 1.0);
                if (sh2 > 0.0) {
                    color += shadeLight(albedo, rough, mat.tint.a, N, V, Lv2,
                                        flashColor * spot * atten2 * sh2);
                }
            }
        }

        float fog = 1.0 - exp(-closestT * fogDensity);
        color = mix(color, fogColor, clamp(fog, 0.0, 0.95));

        imageStore(outDepth, px, vec4(closestT, 0.0, 0.0, 1.0));
    }

    imageStore(outImage, px, vec4(color, 1.0));
}
)glsl";

static const char* g_vsSrc = R"glsl(
#version 450 core
out vec2 uv;
void main() {
    uint idx = gl_VertexID;
    vec2 pos = vec2((idx << 1) & 2, idx & 2);
    uv = pos;
    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
)glsl";

static const char* g_fsSrc = R"glsl(
#version 450 core
in vec2 uv;
out vec4 fragColor;
uniform sampler2D screenTex;
uniform vec2 resolution;
uniform float exposure;
uniform float bloomStrength;
uniform float bloomThreshold;

vec3 acesFilm(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14),
                 0.0, 1.0);
}

void main() {
    vec3 hdr = texture(screenTex, uv).rgb;

    // Lightweight spiral bloom: 12 HDR taps at two radii. Enough to make
    // emissive panels and bright highlights glow without a second pass.
    vec2 texel = 1.0 / max(resolution, vec2(1.0));
    vec3 bloom = vec3(0.0);
    for (int i = 0; i < 12; i++) {
        float ang = float(i) * 2.39996323;
        float r = (i < 6 ? 2.5 : 6.5);
        vec2 off = vec2(cos(ang), sin(ang)) * texel * r;
        vec3 s = texture(screenTex, uv + off).rgb;
        float lum = dot(s, vec3(0.2126, 0.7152, 0.0722));
        if (lum > bloomThreshold) bloom += s;
    }
    hdr += bloom * (bloomStrength / 12.0);

    hdr *= exposure;
    hdr = acesFilm(hdr);

    // Subtle lens vignette.
    vec2 q = uv - 0.5;
    hdr *= 1.0 - 0.20 * dot(q, q);

    hdr = pow(max(hdr, vec3(0.0)), vec3(1.0 / 2.2));
    fragColor = vec4(hdr, 1.0);
}
)glsl";

Renderer::Renderer() = default;

Renderer::~Renderer() {
    shutdown();
}

void Renderer::shutdown() {
    if (m_computeProgram) glDeleteProgram(m_computeProgram);
    if (m_fsQuadProgram) glDeleteProgram(m_fsQuadProgram);
    if (m_outputTex) glDeleteTextures(1, &m_outputTex);
    if (m_depthTex) glDeleteTextures(1, &m_depthTex);
    if (m_texArray) glDeleteTextures(1, &m_texArray);
    if (m_planeSSBO) glDeleteBuffers(1, &m_planeSSBO);
    if (m_lightSSBO) glDeleteBuffers(1, &m_lightSSBO);
    if (m_matSSBO) glDeleteBuffers(1, &m_matSSBO);
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
    m_computeProgram = 0;
    m_fsQuadProgram = 0;
    m_outputTex = 0;
    m_depthTex = 0;
    m_texArray = 0;
    m_planeSSBO = 0;
    m_lightSSBO = 0;
    m_matSSBO = 0;
    m_vao = 0;
}

bool Renderer::checkGlError(const char* context) {
    GLenum err;
    bool hadError = false;
    while ((err = glGetError()) != GL_NO_ERROR) {
        fprintf(stderr, "OpenGL error 0x%x at %s\n", err, context);
        hadError = true;
    }
    return hadError;
}

GLuint Renderer::compileShader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        char log[2048];
        GLsizei len;
        glGetShaderInfoLog(shader, sizeof(log), &len, log);
        fprintf(stderr, "Shader compile error (%s): %.*s\n",
                type == GL_VERTEX_SHADER ? "VS" :
                type == GL_FRAGMENT_SHADER ? "FS" : "CS",
                len, log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint Renderer::linkProgram(GLuint vs, GLuint fs) {
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);

    GLint linked = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[2048];
        GLsizei len;
        glGetProgramInfoLog(prog, sizeof(log), &len, log);
        fprintf(stderr, "Program link error: %.*s\n", len, log);
        glDeleteProgram(prog);
        return 0;
    }

    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

GLuint Renderer::linkComputeProgram(const char* src) {
    GLuint shader = compileShader(GL_COMPUTE_SHADER, src);
    if (!shader) return 0;

    GLuint prog = glCreateProgram();
    glAttachShader(prog, shader);
    glLinkProgram(prog);

    GLint linked = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[2048];
        GLsizei len;
        glGetProgramInfoLog(prog, sizeof(log), &len, log);
        fprintf(stderr, "Compute program link error: %.*s\n", len, log);
        glDeleteProgram(prog);
        glDeleteShader(shader);
        return 0;
    }

    glDeleteShader(shader);
    return prog;
}

namespace {
struct MatDef {
    float tint[4];
    float params[4];
};

// Indexed by material id; must match MAX_MATERIALS in the compute shader
// and the texture layer order in generateTextures().
const MatDef g_materials[kNumMaterials] = {
    { {0.95f, 0.93f, 0.90f, 0.03f}, {0.15f, 0.85f, 0.45f, 1.00f} }, // concrete
    { {0.80f, 0.85f, 0.94f, 0.18f}, {0.03f, 0.66f, 0.10f, 0.35f} }, // metal floor
    { {0.90f, 0.92f, 1.00f, 0.04f}, {0.04f, 0.92f, 0.05f, 0.35f} }, // ceiling
    { {0.88f, 0.92f, 1.00f, 0.30f}, {0.03f, 0.50f, 0.10f, 0.45f} }, // brushed metal
    { {1.00f, 0.95f, 0.92f, 0.25f}, {0.16f, 0.55f, 0.30f, 0.90f} }, // accent
    { {1.00f, 0.95f, 0.90f, 0.06f}, {0.25f, 0.90f, 0.35f, 1.00f} }, // rusted
    { {1.00f, 0.97f, 0.94f, 0.04f}, {0.30f, 0.85f, 0.40f, 1.00f} }, // brick
    { {1.00f, 0.94f, 0.86f, 0.10f}, {0.22f, 0.65f, 0.40f, 1.00f} }, // wood
    { {1.00f, 1.00f, 1.00f, 0.30f}, {0.10f, 0.50f, 0.20f, 0.80f} }, // hazard
    { {0.92f, 0.95f, 1.00f, 0.40f}, {0.22f, 0.45f, 0.30f, 1.00f} }, // steel
    { {1.00f, 1.00f, 1.00f, 0.05f}, {0.02f, 0.40f, 0.05f, 0.20f} }, // light panel
};
} // namespace

void Renderer::generateTextures() {
    m_texSize = 512;

    glGenTextures(1, &m_texArray);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_texArray);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_SRGB8, m_texSize, m_texSize,
                 kNumMaterials, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);

    auto upload = [&](int layer, const std::vector<uint8_t>& data) {
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer,
                        m_texSize, m_texSize, 1, GL_RGB, GL_UNSIGNED_BYTE,
                        data.data());
    };

    upload(0, TextureGenerator::generateConcrete(m_texSize));
    upload(1, TextureGenerator::generateMetalFloor(m_texSize));
    upload(2, TextureGenerator::generateCeiling(m_texSize));
    upload(3, TextureGenerator::generateBrushedMetal(m_texSize));
    upload(4, TextureGenerator::generateAccent(m_texSize));
    upload(5, TextureGenerator::generateRustedMetal(m_texSize));
    upload(6, TextureGenerator::generateBrick(m_texSize));
    upload(7, TextureGenerator::generateWood(m_texSize));
    upload(8, TextureGenerator::generateHazardStripe(m_texSize));
    upload(9, TextureGenerator::generateSteelPanel(m_texSize));
    upload(10, TextureGenerator::generateLightPanel(m_texSize));

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    if (GLEW_EXT_texture_filter_anisotropic) {
        GLfloat maxAniso = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT,
                        std::min(16.0f, maxAniso));
    }

    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    checkGlError("generateTextures");
}

void Renderer::uploadMaterialTable() {
    std::vector<GPUMaterial> mats(kNumMaterials);
    for (int i = 0; i < kNumMaterials; i++) {
        mats[i].tint = glm::vec4(g_materials[i].tint[0], g_materials[i].tint[1],
                                 g_materials[i].tint[2], g_materials[i].tint[3]);
        mats[i].params = glm::vec4(g_materials[i].params[0], g_materials[i].params[1],
                                   g_materials[i].params[2], g_materials[i].params[3]);
    }

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_matSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 sizeof(GPUMaterial) * kNumMaterials,
                 mats.data(), GL_STATIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, m_matSSBO);
}

void Renderer::allocateOutput() {
    if (!m_outputTex) glGenTextures(1, &m_outputTex);
    glBindTexture(GL_TEXTURE_2D, m_outputTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, m_width, m_height, 0,
                 GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    if (!m_depthTex) glGenTextures(1, &m_depthTex);
    glBindTexture(GL_TEXTURE_2D, m_depthTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, m_width, m_height, 0,
                 GL_RED, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

bool Renderer::init(int width, int height) {
    m_width = width;
    m_height = height;

    m_computeProgram = linkComputeProgram(g_computeSrc);
    if (!m_computeProgram) {
        fprintf(stderr, "Failed to compile compute shader\n");
        return false;
    }

    GLuint vs = compileShader(GL_VERTEX_SHADER, g_vsSrc);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, g_fsSrc);
    if (!vs || !fs) {
        fprintf(stderr, "Failed to compile fullscreen shaders\n");
        return false;
    }
    m_fsQuadProgram = linkProgram(vs, fs);
    if (!m_fsQuadProgram) {
        fprintf(stderr, "Failed to link fullscreen program\n");
        return false;
    }

    glGenVertexArrays(1, &m_vao);
    allocateOutput();
    generateTextures();

    glGenBuffers(1, &m_planeSSBO);
    glGenBuffers(1, &m_lightSSBO);
    glGenBuffers(1, &m_matSSBO);
    uploadMaterialTable();

    glUseProgram(m_computeProgram);
    m_uCamPos = glGetUniformLocation(m_computeProgram, "camPos");
    m_uCamFwd = glGetUniformLocation(m_computeProgram, "camFwd");
    m_uCamRight = glGetUniformLocation(m_computeProgram, "camRight");
    m_uCamUp = glGetUniformLocation(m_computeProgram, "camUp");
    m_uFovTan = glGetUniformLocation(m_computeProgram, "fovTan");
    m_uAspect = glGetUniformLocation(m_computeProgram, "aspect");
    m_uResolution = glGetUniformLocation(m_computeProgram, "resolution");
    m_uTexSize = glGetUniformLocation(m_computeProgram, "texSize");
    m_uNumPlanes = glGetUniformLocation(m_computeProgram, "numPlanes");
    m_uNumLights = glGetUniformLocation(m_computeProgram, "numLights");
    m_uAmbientIntensity = glGetUniformLocation(m_computeProgram, "ambientIntensity");
    m_uAmbientColor = glGetUniformLocation(m_computeProgram, "ambientColor");
    m_uFogColor = glGetUniformLocation(m_computeProgram, "fogColor");
    m_uFogDensity = glGetUniformLocation(m_computeProgram, "fogDensity");
    m_uTime = glGetUniformLocation(m_computeProgram, "time");
    m_uFlashOn = glGetUniformLocation(m_computeProgram, "flashlightOn");
    m_uFlashPos = glGetUniformLocation(m_computeProgram, "flashPos");
    m_uFlashDir = glGetUniformLocation(m_computeProgram, "flashDir");
    m_uFlashConeCosInner = glGetUniformLocation(m_computeProgram, "flashConeCosInner");
    m_uFlashConeCosOuter = glGetUniformLocation(m_computeProgram, "flashConeCosOuter");
    m_uFlashColor = glGetUniformLocation(m_computeProgram, "flashColor");
    m_uFlashIntensity = glGetUniformLocation(m_computeProgram, "flashIntensity");

    GLuint texLoc = glGetUniformLocation(m_computeProgram, "texArray");
    glUniform1i(texLoc, 0);
    glUniform1f(m_uTexSize, static_cast<float>(m_texSize));
    glUseProgram(0);

    glUseProgram(m_fsQuadProgram);
    m_fsScreenTex = glGetUniformLocation(m_fsQuadProgram, "screenTex");
    m_fsResolution = glGetUniformLocation(m_fsQuadProgram, "resolution");
    m_uExposure = glGetUniformLocation(m_fsQuadProgram, "exposure");
    m_uBloomStrength = glGetUniformLocation(m_fsQuadProgram, "bloomStrength");
    m_uBloomThreshold = glGetUniformLocation(m_fsQuadProgram, "bloomThreshold");
    glUniform1i(m_fsScreenTex, 0);
    glUseProgram(0);

    checkGlError("init");
    return true;
}

void Renderer::resize(int width, int height) {
    m_width = width;
    m_height = height;
    allocateOutput();
}

void Renderer::loadScene(const Level& level) {
    m_numPlanes = static_cast<int>(level.surfaces.size());
    m_numLights = static_cast<int>(level.lights.size());
    m_env = level.env;

    std::vector<GPUPlane> gpuPlanes(m_numPlanes);
    for (int i = 0; i < m_numPlanes; i++) {
        const auto& s = level.surfaces[i];
        gpuPlanes[i].p = glm::vec4(s.position, 0.0f);
        gpuPlanes[i].e1 = glm::vec4(s.edge1, 0.0f);
        gpuPlanes[i].e2 = glm::vec4(s.edge2, 0.0f);
        gpuPlanes[i].n = glm::vec4(s.normal, 0.0f);
        gpuPlanes[i].matId = s.materialId;
        gpuPlanes[i].uvScaleU = s.uvScaleU;
        gpuPlanes[i].uvScaleV = s.uvScaleV;
        gpuPlanes[i].roughness = s.roughness;
        gpuPlanes[i].emissive = glm::vec4(s.emissive, 0.0f);
    }

    std::vector<GPULight> gpuLights(m_numLights);
    for (int i = 0; i < m_numLights; i++) {
        const auto& l = level.lights[i];
        glm::vec3 direction = glm::length(l.direction) > 1e-6f
                                  ? glm::normalize(l.direction)
                                  : glm::vec3(0.0f, -1.0f, 0.0f);
        gpuLights[i].posType = glm::vec4(l.position, static_cast<float>(l.type));
        gpuLights[i].dirRange = glm::vec4(direction, l.range);
        gpuLights[i].colorIntensity = glm::vec4(l.color, l.intensity);
        gpuLights[i].cone = glm::vec4(
            l.radius,
            std::cos(glm::radians(l.innerConeDeg)),
            std::cos(glm::radians(l.outerConeDeg)),
            l.softness);
        gpuLights[i].flags = glm::vec4(l.castsShadow ? 1.0f : 0.0f,
                                       l.flicker ? 1.0f : 0.0f,
                                       l.enabled ? 1.0f : 0.0f,
                                       0.0f);
    }

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_planeSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 sizeof(GPUPlane) * m_numPlanes,
                 gpuPlanes.data(), GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_planeSSBO);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_lightSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 sizeof(GPULight) * m_numLights,
                 gpuLights.data(), GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_lightSSBO);

    checkGlError("loadScene");
}

void Renderer::render(const glm::vec3& camPos, const glm::vec3& camFwd,
                      const glm::vec3& camRight, const glm::vec3& camUp,
                      float fovTan, float aspect,
                      bool flashOn, const glm::vec3& flashPos,
                      const glm::vec3& flashDir, float flashConeDeg,
                      float time) {
    glUseProgram(m_computeProgram);

    float outerRad = glm::radians(flashConeDeg * 0.5f);
    float innerRad = outerRad * Lighting::kFlashlightInnerConeScale;

    glUniform3fv(m_uCamPos, 1, &camPos[0]);
    glUniform3fv(m_uCamFwd, 1, &camFwd[0]);
    glUniform3fv(m_uCamRight, 1, &camRight[0]);
    glUniform3fv(m_uCamUp, 1, &camUp[0]);
    glUniform1f(m_uFovTan, fovTan);
    glUniform1f(m_uAspect, aspect);
    glUniform2f(m_uResolution, static_cast<float>(m_width), static_cast<float>(m_height));
    glUniform1i(m_uNumPlanes, m_numPlanes);
    glUniform1i(m_uNumLights, m_numLights);
    glUniform1f(m_uAmbientIntensity, m_env.ambientIntensity);
    glUniform3fv(m_uAmbientColor, 1, &m_env.ambientColor[0]);
    glUniform3fv(m_uFogColor, 1, &m_env.fogColor[0]);
    glUniform1f(m_uFogDensity, m_env.fogDensity);
    glUniform1f(m_uTime, time);
    glUniform1i(m_uFlashOn, flashOn ? 1 : 0);
    glUniform3fv(m_uFlashPos, 1, &flashPos[0]);
    glUniform3fv(m_uFlashDir, 1, &flashDir[0]);
    glUniform1f(m_uFlashConeCosInner, std::cos(innerRad));
    glUniform1f(m_uFlashConeCosOuter, std::cos(outerRad));
    glUniform3fv(m_uFlashColor, 1, &m_flashColor[0]);
    glUniform1f(m_uFlashIntensity, m_flashIntensity);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_texArray);
    glBindImageTexture(0, m_outputTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    glBindImageTexture(1, m_depthTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);

    int groupsX = (m_width + 15) / 16;
    int groupsY = (m_height + 15) / 16;
    glDispatchCompute(groupsX, groupsY, 1);

    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

    glUseProgram(m_fsQuadProgram);
    glBindVertexArray(m_vao);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_outputTex);
    glUniform1i(m_fsScreenTex, 0);
    glUniform2f(m_fsResolution, static_cast<float>(m_width),
                static_cast<float>(m_height));
    glUniform1f(m_uExposure, m_env.exposure);
    glUniform1f(m_uBloomStrength, m_env.bloomStrength);
    glUniform1f(m_uBloomThreshold, m_env.bloomThreshold);

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glBindVertexArray(0);
    glUseProgram(0);

    checkGlError("render");
}
