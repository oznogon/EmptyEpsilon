#include "mesh.h"
#include "textureManager.h"
#include "rendering.h"
#include "components/zone.h"
#include "math/triangulate.h"

#include <algorithm>
#include <cmath>
#include <vector>

Mesh* MeshRenderComponent::getMesh()
{
    if (!mesh.ptr && !mesh.name.empty())
        mesh.ptr = Mesh::getMesh(mesh.name);
    return mesh.ptr;
}

sp::Texture* MeshRenderComponent::getTexture()
{
    if (!texture.ptr && !texture.name.empty())
        texture.ptr = textureManager.getTexture(texture.name);
    return texture.ptr;
}

sp::Texture* MeshRenderComponent::getSpecularTexture()
{
    if (!specular_texture.ptr && !specular_texture.name.empty())
        specular_texture.ptr = textureManager.getTexture(specular_texture.name);
    return specular_texture.ptr;
}

sp::Texture* MeshRenderComponent::getIlluminationTexture()
{
    if (!illumination_texture.ptr && !illumination_texture.name.empty())
        illumination_texture.ptr = textureManager.getTexture(illumination_texture.name);
    return illumination_texture.ptr;
}

sp::Texture* MeshRenderComponent::getNormalTexture()
{
    if (!normal_texture.ptr && !normal_texture.name.empty())
        normal_texture.ptr = textureManager.getTexture(normal_texture.name);
    return normal_texture.ptr;
}

void NebulaRenderer::generateCloudsFromSeed(const Zone* zone)
{
    if (seed == 0)
    {
        last_generated_seed = 0;
        last_generated_cloud_count = 0;
        last_generated_with_zone = false;
        last_generated_zone_outline.clear();
        last_generated_volumetric = false;
        last_generated_volumetric_height = 0.0f;
        return;
    }

    constexpr uint32_t base_cloud_count = 500;
    constexpr uint32_t max_cloud_count = 4000;
    const float density = std::max(0.0f, cloud_density);
    const uint32_t desired_cloud_count = density <= 0.0f
        ? 0
        : static_cast<uint32_t>(std::clamp(
            std::round(density * static_cast<float>(base_cloud_count)), 1.0f,
            static_cast<float>(max_cloud_count)));

    const bool has_zone_shape = zone && zone->hasShape();
    if (zone && !zone->hasShape())
        LOG(Debug, "[nebula-renderer] Asked to generate nebula clouds from seed for a Zone nebula, but the zone has no shape.");

    if (seed == last_generated_seed
        && desired_cloud_count == last_generated_cloud_count
        && has_zone_shape == last_generated_with_zone
        && volumetric == last_generated_volumetric
        && volumetric_height == last_generated_volumetric_height
        && (!has_zone_shape || zone->outline == last_generated_zone_outline))
        return;

    std::vector<uint16_t> zone_triangles;
    std::vector<float> zone_triangle_cumulative;
    bool use_zone = false;
    if (has_zone_shape && Triangulate::process(zone->outline, zone_triangles))
    {
        float total_area = 0.0f;
        for (size_t i = 0; i + 2 < zone_triangles.size(); i += 3)
        {
            const auto& a = zone->outline[zone_triangles[i]];
            const auto& b = zone->outline[zone_triangles[i + 1]];
            const auto& c = zone->outline[zone_triangles[i + 2]];
            total_area += std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) * 0.5f;
            zone_triangle_cumulative.push_back(total_area);
        }

        if (total_area > 0.0f && !zone_triangle_cumulative.empty())
            use_zone = true;
        else
        {
            LOG(Debug, "[nebula-renderer] Zone shape reported with triangles, but couldn't render cumulative area. total_area=", string(total_area), ", zone_triangle_cumulative.size()=", string(static_cast<int>(zone_triangle_cumulative.size())));
            zone_triangles.clear();
            zone_triangle_cumulative.clear();
        }
    }
    else zone_triangles.clear();

    last_generated_seed = seed;
    last_generated_cloud_count = desired_cloud_count;
    last_generated_with_zone = has_zone_shape;
    last_generated_zone_outline = has_zone_shape ? zone->outline : std::vector<glm::vec2>{};
    last_generated_volumetric = volumetric;
    last_generated_volumetric_height = volumetric_height;
    clouds_dirty = false;

    std::mt19937_64 rng(seed);
    clouds.resize(desired_cloud_count);
    const float total_area = use_zone ? zone_triangle_cumulative.back() : 0.0f;
    const float height = volumetric_height > 0.0f ? volumetric_height : radius * 0.35f;

    for (int index = 0; index < static_cast<int>(clouds.size()); index++)
    {
        auto& cloud = clouds[index];
        const float size = std::uniform_real_distribution<float>(256.0f, 2048.0f)(rng);
        const float angle_deg = std::uniform_real_distribution<float>(0.0f, 360.0f)(rng);
        const float sqrt_factor = std::sqrt(std::uniform_real_distribution<float>(0.0f, 1.0f)(rng));
        const int tex_idx = std::uniform_int_distribution<>(1, 3)(rng);
        cloud.size = size;
        cloud.texture.name = "Nebula" + std::to_string(tex_idx) + ".png";
        cloud.offset_z = 0.0f;

        if (use_zone)
        {
            const float pick = std::uniform_real_distribution<float>(0.0f, total_area)(rng);
            auto it = std::upper_bound(zone_triangle_cumulative.begin(), zone_triangle_cumulative.end(), pick);
            size_t triangle_index = static_cast<size_t>(std::distance(zone_triangle_cumulative.begin(), it));
            if (triangle_index >= zone_triangle_cumulative.size())
                triangle_index = zone_triangle_cumulative.size() - 1;

            const size_t base = triangle_index * 3;
            const auto& a = zone->outline[zone_triangles[base]];
            const auto& b = zone->outline[zone_triangles[base + 1]];
            const auto& c = zone->outline[zone_triangles[base + 2]];
            const float r1 = std::sqrt(std::uniform_real_distribution<float>(0.0f, 1.0f)(rng));
            const float r2 = std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
            cloud.offset = (1.0f - r1) * a + r1 * (1.0f - r2) * b + r1 * r2 * c;
            if (volumetric)
            {
                glm::vec3 local{};
                if (NebulaVolumeRenderer::sampleCloudPosition(seed, index, radius, height, local))
                    cloud.offset_z = local.z;
                else
                    cloud.offset_z = std::uniform_real_distribution<float>(-height, height)(rng);
            }
        }
        else if (volumetric)
        {
            glm::vec3 local{};
            if (NebulaVolumeRenderer::sampleCloudPosition(seed, index, radius, height, local))
            {
                cloud.offset = glm::vec2{local.x, local.y};
                cloud.offset_z = local.z;
            }
            else
            {
                const float angle_rad = angle_deg / 180.0f * glm::pi<float>();
                const float dist = sqrt_factor * (radius - size * 0.75f);
                cloud.offset = glm::vec2(std::cos(angle_rad) * dist, std::sin(angle_rad) * dist);
            }
        }
        else
        {
            const float angle_rad = angle_deg / 180.0f * glm::pi<float>();
            const float dist = sqrt_factor * (radius - size * 0.75f);
            cloud.offset = glm::vec2(std::cos(angle_rad) * dist, std::sin(angle_rad) * dist);
        }
        cloud.rotation = std::uniform_real_distribution<float>(0.0f, 360.0f)(rng);
    }
}

