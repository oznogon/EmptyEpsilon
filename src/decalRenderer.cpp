#include "decalRenderer.h"
#include "mesh.h"

#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"

#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/gpuUniforms.h>
#include <graphics/renderTarget.h>
#include <graphics/texture.h>

#include "preferenceManager.h"
#include "shaderRegistry.h"
#include "textureManager.h"

#include <SDL3/SDL_gpu.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include <glm/geometric.hpp>

namespace
{
constexpr float AUTO_DECAL_SIZE_FRACTION = 0.1f;

bool isHeadless()
{
    return PreferencesManager::get("headless") != "";
}

glm::vec3 skyboxFaceUVToPosition(int face, glm::vec2 uv)
{
    const float s = uv.x * 2.0f - 1.0f;
    const float t = uv.y * 2.0f - 1.0f;

    glm::vec3 direction{0.0f};
    switch (face)
    {
    case 0: direction = glm::vec3{-s, -t, -1.0f}; break; // back
    case 1: direction = glm::vec3{-1.0f, -t, s}; break;  // left
    case 2: direction = glm::vec3{s, -t, 1.0f}; break;   // front
    case 3: direction = glm::vec3{1.0f, -t, -s}; break;  // right
    case 4: direction = glm::vec3{s, 1.0f, t}; break;    // top
    case 5: direction = glm::vec3{s, -1.0f, -t}; break;  // bottom
    default: return glm::vec3{0.0f};
    }

    // The starbox vertex shader samples with (x, z, -y), so undo that here.
    return glm::vec3{direction.x, -direction.z, direction.y};
}

glm::mat4 buildDecalTransform(const glm::mat4& model_matrix, const MeshSurfacePoint& surface, const Decal& decal, float auto_size)
{
    const glm::mat3 model_rotation = glm::mat3(model_matrix);
    const glm::mat3 normal_matrix = glm::transpose(glm::inverse(model_rotation));

    const glm::vec3 anchor = glm::vec3(model_matrix * glm::vec4(surface.position, 1.0f));
    const glm::vec3 normal = glm::normalize(normal_matrix * surface.normal);
    const glm::vec3 tangent = glm::normalize(model_rotation * surface.tangent);
    const glm::vec3 bitangent = glm::normalize(model_rotation * surface.bitangent);

    float half_u = decal.half_size.x;
    float half_v = decal.half_size.y;
    if (half_u <= 0.0f)
        half_u = std::max(auto_size, 0.001f);
    if (half_v <= 0.0f)
        half_v = half_u;

    const float angle = glm::radians(-decal.rotation);
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    const glm::vec3 decal_tangent = tangent * c - bitangent * s;
    const glm::vec3 decal_bitangent = tangent * s + bitangent * c;

    const float thickness = std::max(1.0f, std::max(half_u, half_v) * 0.5f);
    const float inv_2hu = 1.0f / (2.0f * half_u);
    const float inv_2hv = 1.0f / (2.0f * half_v);
    const float inv_thickness = 1.0f / thickness;

    const glm::vec4 row0{
        decal_tangent * inv_2hu,
        0.5f - glm::dot(anchor, decal_tangent) * inv_2hu
    };
    const glm::vec4 row1{
        decal_bitangent * inv_2hv,
        0.5f - glm::dot(anchor, decal_bitangent) * inv_2hv
    };
    const glm::vec4 row2{
        normal * inv_thickness,
        -glm::dot(anchor, normal) * inv_thickness
    };
    const glm::vec4 row3{
        0.0f, 0.0f, 0.0f, std::clamp(decal.alpha, 0.0f, 1.0f)
    };

    glm::mat4 transform{1.0f};
    transform[0][0] = row0.x;
    transform[1][0] = row0.y;
    transform[2][0] = row0.z;
    transform[3][0] = row0.w;

    transform[0][1] = row1.x;
    transform[1][1] = row1.y;
    transform[2][1] = row1.z;
    transform[3][1] = row1.w;

    transform[0][2] = row2.x;
    transform[1][2] = row2.y;
    transform[2][2] = row2.z;
    transform[3][2] = row2.w;

    transform[0][3] = row3.x;
    transform[1][3] = row3.y;
    transform[2][3] = row3.z;
    transform[3][3] = row3.w;

    return transform;
}
}

namespace DecalRenderer
{
void renderMeshDecals(const glm::mat4& model_matrix, Mesh* mesh, const std::vector<Decal>& decals)
{
    if (isHeadless() || !mesh || decals.empty())
        return;

    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("decal");
    SDL_GPUGraphicsPipeline* pipeline = (device && pass && commands && stages)
        ? Gpu3D::getPipeline(device, stages, &Gpu3D::meshLayout(),
            Gpu3D::Blend::PremultipliedAlpha, Gpu3D::DepthWrite::Off,
            Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles,
            -1.0f)
        : nullptr;
    if (!pipeline)
        return;

    const float model_scale = std::max(glm::length(glm::vec3(model_matrix[0])), 0.001f);
    const float auto_size = mesh->greatest_distance_from_center * AUTO_DECAL_SIZE_FRACTION * model_scale;
    const glm::vec3 target = glm::vec3(model_matrix * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));

    for (const auto& decal : decals)
    {
        if (!decal.enabled || decal.texture.empty())
            continue;

        const MeshSurfacePoint surface = mesh->getSurfacePointAtUV(decal.center);
        if (!surface.valid)
            continue;

        auto* texture = dynamic_cast<sp::BasicTexture*>(textureManager.getTexture(decal.texture));
        if (!texture || !texture->getGpuTexture())
            continue;

        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        Gpu3D::pushVertexModel(commands, model_matrix);

        sp::gpu::DecalFragmentUniforms frag{};
        frag.decalTransform = buildDecalTransform(model_matrix, surface, decal, auto_size);
        frag.ambientLightDirection = glm::vec4(Gpu3D::ambientDirection(target), 0.0f);
        frag.fogColor = glm::vec4(ShaderRegistry::getFogColor(), ShaderRegistry::getFogStrength());
        frag.fogDistance = ShaderRegistry::getFogDistance();
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));

        SDL_GPUSampler* sampler = sp::gpu::textureSampler(device, false, true,
            sp::MipmapFilter::None, 1.0f);
        Gpu3D::bindOneSampler(pass, texture->getGpuTexture(), sampler);
        mesh->renderGpu(pass);
    }
}

void renderBackgroundSkyboxLayers(
    const glm::mat4& projection,
    const glm::mat4& view,
    float scale,
    const std::vector<BackgroundSkyboxLayer>& layers)
{
    (void)projection;
    (void)view;
    if (isHeadless() || layers.empty())
        return;

    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("skyboxLayer");
    if (!device || !pass || !commands || !stages)
        return;

    struct Vertex
    {
        glm::vec3 position;
        glm::vec2 uv;
    };

    for (const auto& layer : layers)
    {
        if (!layer.active || layer.texture.empty() || layer.alpha <= 0.0f)
            continue;
        if (layer.face < 0 || layer.face > 5)
            continue;
        if (layer.half_size.x <= 0.0f || layer.half_size.y <= 0.0f)
            continue;

        auto* texture = dynamic_cast<sp::BasicTexture*>(textureManager.getTexture(layer.texture));
        if (!texture || !texture->getGpuTexture())
            continue;

        const float min_u = layer.center.x - layer.half_size.x;
        const float max_u = layer.center.x + layer.half_size.x;
        const float min_v = layer.center.y - layer.half_size.y;
        const float max_v = layer.center.y + layer.half_size.y;

        const float u0 = std::clamp(min_u, 0.0f, 1.0f);
        const float u1 = std::clamp(max_u, 0.0f, 1.0f);
        const float v0 = std::clamp(min_v, 0.0f, 1.0f);
        const float v1 = std::clamp(max_v, 0.0f, 1.0f);
        if (u0 >= u1 || v0 >= v1)
            continue;

        const float tex_u0 = std::clamp((u0 - min_u) / (max_u - min_u), 0.0f, 1.0f);
        const float tex_u1 = std::clamp((u1 - min_u) / (max_u - min_u), 0.0f, 1.0f);
        const float tex_v0 = std::clamp((v0 - min_v) / (max_v - min_v), 0.0f, 1.0f);
        const float tex_v1 = std::clamp((v1 - min_v) / (max_v - min_v), 0.0f, 1.0f);

        const std::array<Vertex, 4> vertices{{
            {skyboxFaceUVToPosition(layer.face, {u0, v0}) * scale, {tex_u0, tex_v0}},
            {skyboxFaceUVToPosition(layer.face, {u1, v0}) * scale, {tex_u1, tex_v0}},
            {skyboxFaceUVToPosition(layer.face, {u1, v1}) * scale, {tex_u1, tex_v1}},
            {skyboxFaceUVToPosition(layer.face, {u0, v1}) * scale, {tex_u0, tex_v1}},
        }};

        Gpu3D::pushVertexModel(commands, glm::mat4(1.0f));
        sp::gpu::BasicFragmentUniforms frag{};
        frag.color = glm::vec4(1.0f, 1.0f, 1.0f, std::clamp(layer.alpha, 0.0f, 1.0f));
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));

        SDL_GPUSampler* sampler = sp::gpu::textureSampler(device, false, true,
            sp::MipmapFilter::None, 1.0f);
        Gpu3D::drawQuad(device, stages, vertices.data(),
            texture->getGpuTexture(), sampler,
            Gpu3D::Blend::PremultipliedAlpha, Gpu3D::DepthWrite::Off);
    }
}
}
