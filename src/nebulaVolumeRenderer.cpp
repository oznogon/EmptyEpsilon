#include "nebulaVolumeRenderer.h"

#include "components/rendering.h"

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace
{
    constexpr int kFieldSize = 64;
    constexpr size_t kMaxCachedFields = 8;

    struct PlacementField
    {
        std::vector<uint8_t> pixels;
        uint64_t last_used = 0;
    };

    uint64_t lru_counter = 0;
    std::unordered_map<uint32_t, PlacementField> placement_fields;

    // ---- deterministic 3D density field ----

    uint32_t hashU32(uint32_t x)
    {
        x ^= x >> 16;
        x *= 0x7feb352dU;
        x ^= x >> 15;
        x *= 0x846ca68bU;
        x ^= x >> 16;
        return x;
    }

    float hashCell(int x, int y, int z, uint32_t seed)
    {
        uint32_t h = static_cast<uint32_t>(x) * 0x9e3779b1U;
        h ^= static_cast<uint32_t>(y) * 0x85ebca77U;
        h ^= static_cast<uint32_t>(z) * 0xc2b2ae3dU;
        h ^= seed;
        return static_cast<float>(hashU32(h) & 0x00ffffffU) / static_cast<float>(0x01000000U);
    }

    float valueNoise(float x, float y, float z, uint32_t seed)
    {
        const int ix = static_cast<int>(std::floor(x));
        const int iy = static_cast<int>(std::floor(y));
        const int iz = static_cast<int>(std::floor(z));
        float fx = x - static_cast<float>(ix);
        float fy = y - static_cast<float>(iy);
        float fz = z - static_cast<float>(iz);
        fx = fx * fx * (3.0f - 2.0f * fx);
        fy = fy * fy * (3.0f - 2.0f * fy);
        fz = fz * fz * (3.0f - 2.0f * fz);

        const float n000 = hashCell(ix, iy, iz, seed);
        const float n100 = hashCell(ix + 1, iy, iz, seed);
        const float n010 = hashCell(ix, iy + 1, iz, seed);
        const float n110 = hashCell(ix + 1, iy + 1, iz, seed);
        const float n001 = hashCell(ix, iy, iz + 1, seed);
        const float n101 = hashCell(ix + 1, iy, iz + 1, seed);
        const float n011 = hashCell(ix, iy + 1, iz + 1, seed);
        const float n111 = hashCell(ix + 1, iy + 1, iz + 1, seed);
        const float nx00 = glm::mix(n000, n100, fx);
        const float nx10 = glm::mix(n010, n110, fx);
        const float nx01 = glm::mix(n001, n101, fx);
        const float nx11 = glm::mix(n011, n111, fx);
        return glm::mix(glm::mix(nx00, nx10, fy), glm::mix(nx01, nx11, fy), fz);
    }

    float fbm(float x, float y, float z, uint32_t seed)
    {
        float sum = 0.0f;
        float amp = 0.5f;
        float freq = 1.0f;
        for (int i = 0; i < 4; i++)
        {
            sum += amp * valueNoise(x * freq, y * freq, z * freq, seed + static_cast<uint32_t>(i) * 0x9e3779b9U);
            freq *= 2.0f;
            amp *= 0.5f;
        }
        return sum;
    }

    std::vector<uint8_t> buildField(uint32_t seed)
    {
        std::vector<uint8_t> pixels(static_cast<size_t>(kFieldSize) * kFieldSize * kFieldSize * 4);
        for (int z = 0; z < kFieldSize; z++)
        {
            const float pz = (static_cast<float>(z) + 0.5f) / kFieldSize * 2.0f - 1.0f;
            for (int y = 0; y < kFieldSize; y++)
            {
                const float py = (static_cast<float>(y) + 0.5f) / kFieldSize * 2.0f - 1.0f;
                for (int x = 0; x < kFieldSize; x++)
                {
                    const float px = (static_cast<float>(x) + 0.5f) / kFieldSize * 2.0f - 1.0f;

                    // Domain-warped fBm in the unit volume. The radial envelope
                    // is applied in the shader so the proxy remains a clean
                    // ellipsoid and drift does not clip against a hard volume edge.
                    const float wx = fbm(px * 1.2f + 11.0f, py * 1.2f, pz * 1.2f, seed + 101U) - 0.5f;
                    const float wy = fbm(px * 1.2f, py * 1.2f + 17.0f, pz * 1.2f, seed + 211U) - 0.5f;
                    const float wz = fbm(px * 1.2f, py * 1.2f, pz * 1.2f + 23.0f, seed + 307U) - 0.5f;
                    const float qx = px * 1.35f + wx * 0.7f;
                    const float qy = py * 1.35f + wy * 0.7f;
                    const float qz = pz * 1.35f + wz * 0.7f;

                    const float gas = glm::smoothstep(0.34f, 0.72f, fbm(qx, qy, qz, seed + 401U));
                    const float dust = glm::smoothstep(0.42f, 0.78f,
                        fbm(qx * 1.6f + 5.0f, qy * 1.6f, qz * 1.6f, seed + 503U));
                    const float hotBase = fbm(qx * 2.1f, qy * 2.1f + 3.0f, qz * 2.1f, seed + 601U);
                    const float hot = glm::pow(glm::clamp((hotBase - 0.28f) / 0.52f, 0.0f, 1.0f), 2.5f);

                    const size_t index = (static_cast<size_t>(z) * kFieldSize * kFieldSize
                        + static_cast<size_t>(y) * kFieldSize + x) * 4;
                    pixels[index + 0] = static_cast<uint8_t>(glm::clamp(gas, 0.0f, 1.0f) * 255.0f + 0.5f);
                    pixels[index + 1] = static_cast<uint8_t>(glm::clamp(dust, 0.0f, 1.0f) * 255.0f + 0.5f);
                    pixels[index + 2] = static_cast<uint8_t>(glm::clamp(hot, 0.0f, 1.0f) * 255.0f + 0.5f);
                    pixels[index + 3] = 255;
                }
            }
        }
        return pixels;
    }


    // ---- shape sampling for billboard placement ----

    const std::vector<uint8_t>& placementField(uint32_t seed)
    {
        auto it = placement_fields.find(seed);
        if (it != placement_fields.end())
        {
            it->second.last_used = ++lru_counter;
            return it->second.pixels;
        }
        if (placement_fields.size() >= kMaxCachedFields)
        {
            auto oldest = placement_fields.end();
            for (auto i = placement_fields.begin(); i != placement_fields.end(); ++i)
                if (oldest == placement_fields.end() || i->second.last_used < oldest->second.last_used)
                    oldest = i;
            if (oldest != placement_fields.end())
                placement_fields.erase(oldest);
        }
        PlacementField entry;
        entry.pixels = buildField(seed);
        entry.last_used = ++lru_counter;
        auto result = placement_fields.emplace(seed, std::move(entry));
        return result.first->second.pixels;
    }

    glm::vec4 sampleField(const std::vector<uint8_t>& pixels, const glm::vec3& uvw)
    {
        const glm::vec3 c = glm::clamp(uvw, glm::vec3{0.0f}, glm::vec3{1.0f}) * static_cast<float>(kFieldSize) - glm::vec3{0.5f};
        const glm::ivec3 i0 = glm::floor(c);
        const glm::vec3 f = c - glm::vec3{i0};
        auto texel = [&](int x, int y, int z)
        {
            x = std::clamp(x, 0, kFieldSize - 1);
            y = std::clamp(y, 0, kFieldSize - 1);
            z = std::clamp(z, 0, kFieldSize - 1);
            const size_t idx = (static_cast<size_t>(z) * kFieldSize * kFieldSize
                + static_cast<size_t>(y) * kFieldSize + x) * 4;
            return glm::vec4{pixels[idx], pixels[idx + 1], pixels[idx + 2], pixels[idx + 3]} / 255.0f;
        };
        auto lerp4 = [](const glm::vec4& a, const glm::vec4& b, float t) { return glm::mix(a, b, t); };
        const glm::vec4 z0 = lerp4(
            lerp4(texel(i0.x, i0.y, i0.z), texel(i0.x + 1, i0.y, i0.z), f.x),
            lerp4(texel(i0.x, i0.y + 1, i0.z), texel(i0.x + 1, i0.y + 1, i0.z), f.x), f.y);
        const glm::vec4 z1 = lerp4(
            lerp4(texel(i0.x, i0.y, i0.z + 1), texel(i0.x + 1, i0.y, i0.z + 1), f.x),
            lerp4(texel(i0.x, i0.y + 1, i0.z + 1), texel(i0.x + 1, i0.y + 1, i0.z + 1), f.x), f.y);
        return glm::mix(z0, z1, f.z);
    }

    float smoothstep(float edge0, float edge1, float x)
    {
        const float t = glm::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    void evaluateShape(const std::vector<uint8_t>& field, uint32_t seed, const glm::vec3& p,
        float& coreWeight, float& hazeDensity)
    {
        const float phase = static_cast<float>(seed % 997U) / 997.0f;
        const float time = 0.0f;
        const glm::vec3 flow = glm::vec3{std::sin(time * 0.07f + phase * 5.0f),
            std::cos(time * 0.05f + phase * 3.0f),
            std::sin(time * 0.06f + phase * 7.0f)} * 0.045f;
        const glm::vec3 warp = p + flow * std::sin(time * 0.19f + glm::dot(p, glm::vec3{2.3f, 1.7f, 2.9f}) + phase * 6.0f);
        const glm::vec3 uv = glm::clamp(warp * 0.5f + 0.5f, glm::vec3{0.0f}, glm::vec3{1.0f});
        const glm::vec4 f = sampleField(field, uv);
        const glm::vec4 fine = sampleField(field, uv * 1.87f + glm::vec3{0.137f, 0.071f, 0.193f});
        const glm::vec4 fine2 = sampleField(field, glm::vec3{uv.y, uv.z, uv.x} * 4.3f + glm::vec3{0.53f, 0.31f, 0.17f});
        const float detail = 0.65f;
        const float detailMask = glm::mix(1.0f, 0.38f + 1.15f * fine.b, detail);
        const float gasNoise = std::pow(glm::clamp(f.r, 0.0f, 1.0f), 1.08f) * detailMask;
        const float dustNoise = f.g * glm::mix(1.0f, 0.5f + fine.g, detail);
        const float r = glm::length(p) * 1.2f;
        const float vertical = smoothstep(0.12f, 0.9f, std::abs(p.z));
        const float lobes = std::sin((p.x * 5.7f + p.z * 4.1f) + phase * 17.0f)
            * std::sin((p.y * 6.3f - p.z * 3.7f) + phase * 11.0f)
            + 0.5f * std::sin((p.x * 11.0f - p.y * 9.0f + p.z * 8.0f) + phase * 23.0f);
        const float shapeNoise = glm::clamp(gasNoise * 0.22f + dustNoise * 0.12f + fine.b * 0.18f
            + fine2.b * 0.26f + fine2.r * 0.18f + lobes * 0.18f
            + vertical * (0.18f + 0.42f * fine2.g), 0.0f, 1.0f);
        const float shapeContrast = smoothstep(0.25f, 0.75f, shapeNoise);
        const float coreShape = glm::clamp(0.5f + 0.50f * lobes + 0.80f * (gasNoise - 0.45f)
            + 0.40f * (fine2.g - 0.5f) + vertical * 0.25f * (fine2.r - 0.5f), 0.0f, 1.0f);
        const float coreEnd = glm::mix(0.46f, 0.86f, coreShape);
        coreWeight = 1.0f - smoothstep(coreEnd - 0.12f, coreEnd, r);
        const float hazeCutoff = glm::mix(1.0f, 1.2f, shapeContrast);
        const float hazeEnv = 1.0f - smoothstep(0.60f, hazeCutoff, r);
        const float shell = smoothstep(0.6f, 0.95f, r);
        const float hazeVariance = 0.05f + 2.4f * glm::clamp(shapeNoise * 0.30f + fine2.g * 0.55f
            + fine.g * 0.30f + vertical * fine2.r * 0.35f, 0.0f, 1.0f);
        hazeDensity = hazeEnv * glm::mix(1.0f, hazeVariance, shell);
    }

    uint64_t splitmix64(uint64_t& state)
    {
        uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }

    float rng01(uint64_t& state)
    {
        return static_cast<float>((splitmix64(state) >> 40) & 0xFFFFFFULL) * (1.0f / 16777216.0f);
    }
}

namespace NebulaVolumeRenderer
{
    bool sampleCloudPosition(uint32_t seed, int index, float radius, float height, glm::vec3& out)
    {
        if (radius <= 0.0f)
            return false;
        height = std::max(height, 1.0f);
        const auto& field = placementField(seed);
        uint64_t state = (static_cast<uint64_t>(seed) << 32) ^ (static_cast<uint64_t>(index + 1) * 0x9e3779b97f4a7c15ULL);
        const bool preferShell = (index % 3) == 0;
        for (int attempt = 0; attempt < 96; attempt++)
        {
            const float z = rng01(state) * 2.0f - 1.0f;
            const float phi = rng01(state) * 2.0f * glm::pi<float>();
            const float s = std::sqrt(std::max(0.0f, 1.0f - z * z));
            const float dirLen = std::cbrt(rng01(state)) * 0.985f;
            const glm::vec3 p{s * std::cos(phi) * dirLen, s * std::sin(phi) * dirLen, z * dirLen};
            float coreWeight = 0.0f;
            float hazeDensity = 0.0f;
            evaluateShape(field, seed, p, coreWeight, hazeDensity);
            const float target = preferShell
                ? glm::clamp(hazeDensity * (1.0f - 0.65f * coreWeight), 0.0f, 1.0f)
                : glm::clamp(coreWeight * 0.72f + hazeDensity * 0.45f, 0.0f, 1.0f);
            if (rng01(state) < target)
            {
                out = glm::vec3{p.x * radius * 1.2f, p.y * radius * 1.2f, p.z * height * 1.2f};
                return true;
            }
        }
        return false;
    }
}
