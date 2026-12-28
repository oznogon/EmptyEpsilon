#include "planet.h"
#include "components/rendering.h"
#include "engine.h"
#include "textureManager.h"
#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/renderTarget.h>
#include <SDL3/SDL_gpu.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

static Mesh* planet_mesh[16];
static SDL_GPUBuffer* planet_ring_vertex_buffer = nullptr;
static SDL_GPUBuffer* planet_ring_index_buffer = nullptr;

namespace
{
    constexpr int RING_PROFILE_SIZE = 256;
    constexpr size_t MAX_RING_PROFILES = 16;

    struct RingProfileTexture
    {
        uint32_t key = 0;
        SDL_GPUTexture* texture = nullptr;
        uint64_t last_used = 0;
        uint64_t last_frame = 0;
    };

    std::vector<RingProfileTexture> ring_profiles;
    uint64_t ring_profile_use_count = 0;
    uint64_t ring_profile_frame = 0;

    float ringHash21(glm::vec2 p)
    {
        p = glm::fract(p * glm::vec2(123.34f, 456.21f));
        p += glm::dot(p, p + glm::vec2(45.32f));
        return glm::fract(p.x * p.y);
    }

    float ringValueNoise(glm::vec2 p)
    {
        glm::vec2 i = glm::floor(p);
        glm::vec2 f = glm::fract(p);
        f = f * f * (3.0f - 2.0f * f);
        float a = ringHash21(i);
        float b = ringHash21(i + glm::vec2(1.0f, 0.0f));
        float c = ringHash21(i + glm::vec2(0.0f, 1.0f));
        float d = ringHash21(i + glm::vec2(1.0f, 1.0f));
        return glm::mix(glm::mix(a, b, f.x), glm::mix(c, d, f.x), f.y);
    }

    float ringFbm(glm::vec2 p)
    {
        float value = 0.0f;
        float amplitude = 0.5f;
        for (int i = 0; i < 4; i++)
        {
            value += amplitude * ringValueNoise(p);
            p = p * 2.03f + glm::vec2(17.1f, 9.2f);
            amplitude *= 0.5f;
        }
        return value;
    }

    uint32_t makeRingProfileKey(float frequency, float contrast, float gaps)
    {
        const uint32_t f = static_cast<uint32_t>(std::lround(frequency * 1023.0f));
        const uint32_t c = static_cast<uint32_t>(std::lround(contrast * 1023.0f));
        const uint32_t g = static_cast<uint32_t>(std::lround(gaps * 1023.0f));
        return f | (c << 10) | (g << 20);
    }

    SDL_GPUTexture* createRingProfileTexture(SDL_GPUDevice* device,
        float frequency, float contrast, float gaps)
    {
        if (!device) return nullptr;

        std::array<uint8_t, RING_PROFILE_SIZE * 4> pixels{};
        const float gap_threshold = 0.12f + 0.6f * std::pow(gaps, 5.0f);
        for (int n = 0; n < RING_PROFILE_SIZE; n++)
        {
            const float t = static_cast<float>(n) / static_cast<float>(RING_PROFILE_SIZE - 1);
            const float band_coord = t * (1.0f + 39.0f * frequency);
            float no = 0.65f * ringFbm(glm::vec2(band_coord + 3.1f, 11.7f))
                + 0.35f * ringFbm(glm::vec2(band_coord * 2.7f + 19.3f, 5.1f));
            no = std::clamp((no - 0.25f) / 0.55f, 0.0f, 1.0f);
            const float band = std::clamp(1.0f - contrast * (1.0f - no), 0.0f, 1.0f);

            const float gap_noise = std::clamp(
                (ringValueNoise(glm::vec2(t * 1.3f + 0.23f, 1.0f)) - 0.12f) / 0.32f,
                0.0f, 1.0f);
            const float gap_mask = glm::smoothstep(gap_threshold, gap_threshold + 0.025f, gap_noise);
            const float edge_fade = glm::smoothstep(0.0f, 0.055f, t)
                * (1.0f - glm::smoothstep(0.945f, 1.0f, t));
            const float profile = std::clamp(0.35f + 0.75f * band, 0.0f, 1.0f);
            const float alpha = profile * gap_mask * edge_fade;
            pixels[n * 4 + 0] = static_cast<uint8_t>(std::lround(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
            pixels[n * 4 + 1] = static_cast<uint8_t>(std::lround(band * 255.0f));
            pixels[n * 4 + 2] = 0;
            pixels[n * 4 + 3] = 255;
        }

        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = RING_PROFILE_SIZE;
        info.height = 1;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        SDL_GPUTexture* texture = SDL_CreateGPUTexture(device, &info);
        if (!texture) return nullptr;

        SDL_GPUTransferBufferCreateInfo transfer_info{};
        transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        transfer_info.size = static_cast<Uint32>(pixels.size());
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &transfer_info);
        if (!transfer)
        {
            SDL_ReleaseGPUTexture(device, texture);
            return nullptr;
        }
        void* mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
        if (!mapped)
        {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            SDL_ReleaseGPUTexture(device, texture);
            return nullptr;
        }
        std::memcpy(mapped, pixels.data(), pixels.size());
        SDL_UnmapGPUTransferBuffer(device, transfer);

        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
        if (!commands)
        {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            SDL_ReleaseGPUTexture(device, texture);
            return nullptr;
        }
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        SDL_GPUTextureTransferInfo source{};
        source.transfer_buffer = transfer;
        source.offset = 0;
        source.pixels_per_row = RING_PROFILE_SIZE;
        source.rows_per_layer = 1;
        SDL_GPUTextureRegion dest{};
        dest.texture = texture;
        dest.w = RING_PROFILE_SIZE;
        dest.h = 1;
        dest.d = 1;
        SDL_UploadToGPUTexture(copy, &source, &dest, false);
        SDL_EndGPUCopyPass(copy);
        const bool submitted = SDL_SubmitGPUCommandBuffer(commands);
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        if (!submitted)
        {
            SDL_ReleaseGPUTexture(device, texture);
            return nullptr;
        }
        return texture;
    }

    SDL_GPUTexture* getRingProfileTexture(SDL_GPUDevice* device,
        float frequency, float contrast, float gaps)
    {
        const uint32_t key = makeRingProfileKey(frequency, contrast, gaps);
        const uint64_t use = ++ring_profile_use_count;
        for (auto& entry : ring_profiles)
        {
            if (entry.key == key && entry.texture)
            {
                entry.last_used = use;
                entry.last_frame = ring_profile_frame;
                return entry.texture;
            }
        }
        if (ring_profiles.size() >= MAX_RING_PROFILES)
        {
            auto oldest = ring_profiles.end();
            for (auto it = ring_profiles.begin(); it != ring_profiles.end(); ++it)
            {
                // Do not release textures still referenced by this frame's
                // pending render pass; evict them on a later frame instead.
                if (it->last_frame >= ring_profile_frame) continue;
                if (oldest == ring_profiles.end() || it->last_used < oldest->last_used)
                    oldest = it;
            }
            if (oldest != ring_profiles.end())
            {
                if (oldest->texture) SDL_ReleaseGPUTexture(device, oldest->texture);
                ring_profiles.erase(oldest);
            }
        }
        SDL_GPUTexture* texture = createRingProfileTexture(device, frequency, contrast, gaps);
        if (!texture) return nullptr;
        ring_profiles.push_back({key, texture, use, ring_profile_frame});
        return texture;
    }

    bool ensureRingBuffers(SDL_GPUDevice* device)
    {
        if (planet_ring_vertex_buffer && planet_ring_index_buffer) return true;
        if (planet_ring_vertex_buffer)
        {
            SDL_ReleaseGPUBuffer(device, planet_ring_vertex_buffer);
            planet_ring_vertex_buffer = nullptr;
        }
        if (planet_ring_index_buffer)
        {
            SDL_ReleaseGPUBuffer(device, planet_ring_index_buffer);
            planet_ring_index_buffer = nullptr;
        }
        static const float vertices[] = {
            -1.0f, -1.0f, 0.0f, 1.0f, -1.0f, 0.0f,
            1.0f, 1.0f, 0.0f, -1.0f, 1.0f, 0.0f
        };
        planet_ring_vertex_buffer = Gpu3D::createStaticBuffer(
            device, vertices, sizeof(vertices), false);
        static const uint16_t indices[] = {0, 2, 1, 0, 3, 2};
        planet_ring_index_buffer = Gpu3D::createStaticBuffer(
            device, indices, sizeof(indices), true);
        if (!planet_ring_vertex_buffer || !planet_ring_index_buffer)
        {
            if (planet_ring_vertex_buffer) SDL_ReleaseGPUBuffer(device, planet_ring_vertex_buffer);
            if (planet_ring_index_buffer) SDL_ReleaseGPUBuffer(device, planet_ring_index_buffer);
            planet_ring_vertex_buffer = nullptr;
            planet_ring_index_buffer = nullptr;
            return false;
        }
        return true;
    }
}

void shutdownPlanetRenderer()
{
    SDL_GPUDevice* device = sp::gpu::getDevice();
    if (device)
    {
        if (planet_ring_vertex_buffer) SDL_ReleaseGPUBuffer(device, planet_ring_vertex_buffer);
        if (planet_ring_index_buffer) SDL_ReleaseGPUBuffer(device, planet_ring_index_buffer);
        for (auto& profile : ring_profiles)
            if (profile.texture) SDL_ReleaseGPUTexture(device, profile.texture);
    }
    planet_ring_vertex_buffer = nullptr;
    planet_ring_index_buffer = nullptr;
    ring_profiles.clear();
}

class PlanetMeshGenerator
{
public:
    std::vector<MeshVertex> vertices;
    int max_iterations;

    PlanetMeshGenerator(int iterations)
    {
        max_iterations = iterations;

        createFace(0, glm::vec3(0, 0, 1), glm::vec3(0, 1, 0), glm::vec3(1, 0, 0), glm::vec2(0, 1), glm::vec2(0, 0.5), glm::vec2(0.25, 0.5));
        createFace(0, glm::vec3(0, 0, 1), glm::vec3(1, 0, 0), glm::vec3(0,-1, 0), glm::vec2(0.25, 1), glm::vec2(0.25, 0.5), glm::vec2(0.5, 0.5));
        createFace(0, glm::vec3(0, 0, 1), glm::vec3(0,-1, 0), glm::vec3(-1, 0, 0), glm::vec2(0.5, 1), glm::vec2(0.5, 0.5), glm::vec2(0.75, 0.5));
        createFace(0, glm::vec3(0, 0, 1), glm::vec3(-1, 0, 0), glm::vec3(0, 1, 0), glm::vec2(0.75, 1), glm::vec2(0.75, 0.5), glm::vec2(1.0, 0.5));

        createFace(0, glm::vec3(0, 0,-1), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec2(0, 0), glm::vec2(0.25, 0.5), glm::vec2(0.0, 0.5));
        createFace(0, glm::vec3(0, 0,-1), glm::vec3(0,-1, 0), glm::vec3(1, 0, 0), glm::vec2(0.25, 0), glm::vec2(0.5, 0.5), glm::vec2(0.25, 0.5));
        createFace(0, glm::vec3(0, 0,-1), glm::vec3(-1, 0, 0), glm::vec3(0,-1, 0), glm::vec2(0.5, 0), glm::vec2(0.75, 0.5), glm::vec2(0.5, 0.5));
        createFace(0, glm::vec3(0, 0,-1), glm::vec3(0,1, 0), glm::vec3(-1, 0, 0), glm::vec2(0.75, 0), glm::vec2(1.0, 0.5), glm::vec2(0.75, 0.5));

        for(unsigned int n=0; n<vertices.size(); n++)
        {
            float u = vec2ToAngle(glm::vec2(vertices[n].position[1], vertices[n].position[0])) / 360.0f;
            if (u < 0.0f)
                u = 1.0f + u;
            if (std::abs(u - vertices[n].uv[0]) > 0.5f)
                u += 1.0f;
            vertices[n].uv[0] = u;
            vertices[n].uv[1] = 0.5f + vec2ToAngle(glm::vec2(glm::length(glm::vec2(vertices[n].position[0], vertices[n].position[1])), -vertices[n].position[2])) / 180.0f;
        }
    }

    void createFace(int iteration, glm::vec3 v0, glm::vec3 v1, glm::vec3 v2, glm::vec2 uv0, glm::vec2 uv1, glm::vec2 uv2)
    {
        if (iteration < max_iterations)
        {
            glm::vec3 v01 = v0 + v1;
            glm::vec3 v12 = v1 + v2;
            glm::vec3 v02 = v0 + v2;
            glm::vec2 uv01 = (uv0 + uv1) / 2.0f;
            glm::vec2 uv12 = (uv1 + uv2) / 2.0f;
            glm::vec2 uv02 = (uv0 + uv2) / 2.0f;
            v01 /= glm::length(v01);
            v12 /= glm::length(v12);
            v02 /= glm::length(v02);
            createFace(iteration + 1, v0, v01, v02, uv0, uv01, uv02);
            createFace(iteration + 1, v01, v1, v12, uv01, uv1, uv12);
            createFace(iteration + 1, v01, v12, v02, uv01, uv12, uv02);
            createFace(iteration + 1, v2, v02, v12, uv2, uv02, uv12);
        }else{
            vertices.emplace_back();
            vertices.back().position[0] = v0.x;
            vertices.back().position[1] = v0.y;
            vertices.back().position[2] = v0.z;
            vertices.back().normal[0] = v0.x;
            vertices.back().normal[1] = v0.y;
            vertices.back().normal[2] = v0.z;
            vertices.back().uv[0] = uv0.x;
            vertices.back().uv[1] = uv0.y;

            vertices.emplace_back();
            vertices.back().position[0] = v1.x;
            vertices.back().position[1] = v1.y;
            vertices.back().position[2] = v1.z;
            vertices.back().normal[0] = v1.x;
            vertices.back().normal[1] = v1.y;
            vertices.back().normal[2] = v1.z;
            vertices.back().uv[0] = uv1.x;
            vertices.back().uv[1] = uv1.y;

            vertices.emplace_back();
            vertices.back().position[0] = v2.x;
            vertices.back().position[1] = v2.y;
            vertices.back().position[2] = v2.z;
            vertices.back().normal[0] = v2.x;
            vertices.back().normal[1] = v2.y;
            vertices.back().normal[2] = v2.z;
            vertices.back().uv[0] = uv2.x;
            vertices.back().uv[1] = uv2.y;
        }
    }
};

void PlanetRenderSystem::update(float delta)
{
}

void PlanetRenderSystem::render3D(sp::ecs::Entity e, sp::Transform& transform, PlanetRender& pr)
{
    float distance = glm::length(camera_position - glm::vec3(transform.getPosition().x, transform.getPosition().y, pr.distance_from_movement_plane));

    //view_scale ~= about the size the planet is on the screen.
    float view_scale = pr.size / distance;
    int level_of_detail = 4;
    if (view_scale < 0.01f)
        level_of_detail = 2;
    if (view_scale < 0.1f)
        level_of_detail = 3;

    if (pr.texture != "" && pr.size > 0)
    {
        if (!planet_mesh[level_of_detail])
        {
            PlanetMeshGenerator planet_mesh_generator(level_of_detail);
            planet_mesh[level_of_detail] = new Mesh(std::move(planet_mesh_generator.vertices));
        }

        auto position = transform.getPosition();
        auto model_matrix = glm::translate(glm::identity<glm::mat4>(), glm::vec3{ position.x, position.y, pr.distance_from_movement_plane });
        model_matrix = glm::rotate(model_matrix, glm::radians(transform.getRotation()), glm::vec3{ 0.f, 0.f, 1.f });

        SDL_GPUDevice* device = sp::gpu::getDevice();
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("planet");
        SDL_GPUGraphicsPipeline* pipeline = (device && pass && stages) ? Gpu3D::getPipeline(device,
            stages, &Gpu3D::meshLayout(), Gpu3D::currentBlend(), Gpu3D::currentDepthWrite(),
            Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles) : nullptr;
        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;
        if (pipeline && Gpu3D::resolveTexture(device, textureManager.getTexture(pr.texture), gpu_texture, sampler))
        {
            auto planet_matrix = glm::scale(model_matrix, glm::vec3(pr.size));
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            Gpu3D::pushVertexModel(commands, planet_matrix);
            Gpu3D::pushPlanet(commands,
                Gpu3D::specularDirection(planet_matrix * glm::vec4{glm::vec3{0.f}, 1.f}),
                glm::vec4(1.0f), glm::vec4(pr.atmosphere_color, 1.0f), engine->getElapsedTime());
            Gpu3D::bindOneSampler(pass, gpu_texture, sampler);
            planet_mesh[level_of_detail]->renderGpu(pass);
        }
    }
}

void PlanetRenderSystem::renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity e, glm::vec2 screen_position, float scale, float rotation, PlanetRender& component)
{
    auto physics = e.getComponent<sp::Physics>();
    if (physics)
    {
        renderer.fillCircle(screen_position, physics->getSize().x * scale, glm::u8vec4(component.atmosphere_color * 255.f, 128));
    }
}

void PlanetTransparentRenderSystem::update(float delta)
{
    (void)delta;
    ring_profile_frame++;
}

void PlanetTransparentRenderSystem::render3D(sp::ecs::Entity e, sp::Transform& transform, PlanetRender& pr)
{
    float distance = glm::length(camera_position - glm::vec3(transform.getPosition().x, transform.getPosition().y, pr.distance_from_movement_plane));

    // view_scale ~= about the size the planet is on the screen.
    float view_scale = pr.size / distance;
    int level_of_detail = 4;
    if (view_scale < 0.01f) level_of_detail = 2;
    if (view_scale < 0.1f) level_of_detail = 3;

    auto position = transform.getPosition();
    auto model_matrix = glm::translate(glm::identity<glm::mat4>(), glm::vec3{ position.x, position.y, pr.distance_from_movement_plane });
    model_matrix = glm::rotate(model_matrix, glm::radians(transform.getRotation()), glm::vec3{ 0.f, 0.f, 1.f });

    // Generate a radial texture and render it as a ring around the planet, if
    // enabled.
    if (pr.ring)
    {
        const float planet_size = rendering_sanitize::range(pr.size, 0.0f, 1000000.0f, 0.0f);
        const float relative_radius = rendering_sanitize::range(
            pr.getRingRelativeRadius(), 1.0f, 100.0f, 1.5f);
        const float inner_radius = std::max(0.0f, planet_size * relative_radius);
        const float ring_width = rendering_sanitize::range(
            pr.getRingWidth(), 0.0f, 1000000.0f, 0.0f);
        const float outer_radius = inner_radius + ring_width;
        const float band_frequency = rendering_sanitize::range(
            pr.getRingBandFrequency(), 0.0f, 1.0f, 0.4f);
        const float band_contrast = rendering_sanitize::range(
            pr.getRingBandContrast(), 0.0f, 1.0f, 0.65f);
        const float gaps = rendering_sanitize::range(pr.getRingGaps(), 0.0f, 1.0f, 0.5f);
        const float opacity = rendering_sanitize::range(
            pr.getRingOpacity(), 0.0f, 1.0f, 0.85f);
        const glm::vec4 ring_color(
            rendering_sanitize::range(pr.ring_color.r, 0.0f, 1.0f, 0.0f),
            rendering_sanitize::range(pr.ring_color.g, 0.0f, 1.0f, 0.0f),
            rendering_sanitize::range(pr.ring_color.b, 0.0f, 1.0f, 0.0f),
            1.0f);

        SDL_GPUDevice* device = sp::gpu::getDevice();
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("planetRing");

        if (outer_radius > 0.0f
            && ring_width > 0.0f
            && device
            && pass
            && commands
            && stages
        )
        {
            SDL_GPUTexture* profile_texture =
                getRingProfileTexture(device, band_frequency, band_contrast, gaps);
            // Draw the ring around the planet's equator.
            // TODO: Tilt the ring? Or tilt the whole planet?
            SDL_GPUGraphicsPipeline* pipeline = Gpu3D::getPipeline(device, stages,
                &Gpu3D::positionLayout(), Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off,
                Gpu3D::DepthTest::On, Gpu3D::Cull::None, Gpu3D::Topology::Triangles);
            if (profile_texture
                && pipeline
                && ensureRingBuffers(device))
            {
                auto ring_matrix = glm::translate(glm::identity<glm::mat4>(),
                    glm::vec3{position.x, position.y, pr.distance_from_movement_plane});
                ring_matrix = glm::scale(ring_matrix, glm::vec3{outer_radius, outer_radius, 1.0f});
                SDL_BindGPUGraphicsPipeline(pass, pipeline);

                Gpu3D::pushVertexModel(commands, ring_matrix);
                Gpu3D::pushPlanetRing(commands, ring_color,
                    inner_radius / outer_radius,
                    band_frequency, band_contrast, gaps, opacity);
                Gpu3D::bindOneSampler(pass, profile_texture,
                    sp::gpu::linearClampSampler(device));
                SDL_GPUBuffer* vbos[] = {planet_ring_vertex_buffer};
                Gpu3D::bindBuffersAndDraw(pass, vbos, 1, planet_ring_index_buffer, 6, 0);
            }
        }
    }

    if (pr.cloud_texture != "" && pr.cloud_size > 0)
    {
        if (!planet_mesh[level_of_detail])
        {
            PlanetMeshGenerator planet_mesh_generator(level_of_detail);
            planet_mesh[level_of_detail] = new Mesh(std::move(planet_mesh_generator.vertices));
        }

        SDL_GPUDevice* device = sp::gpu::getDevice();
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("planet");
        SDL_GPUGraphicsPipeline* pipeline = (device && pass && stages) ? Gpu3D::getPipeline(device,
            stages, &Gpu3D::meshLayout(), Gpu3D::currentBlend(), Gpu3D::currentDepthWrite(),
            Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles) : nullptr;
        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;

        if (pipeline && Gpu3D::resolveTexture(device, textureManager.getTexture(pr.cloud_texture), gpu_texture, sampler))
        {
            auto cloud_matrix = glm::scale(model_matrix, glm::vec3(pr.cloud_size));
            cloud_matrix = glm::rotate(cloud_matrix, glm::radians(engine->getElapsedTime() * 1.0f), glm::vec3(0.f, 0.f, 1.f));
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            Gpu3D::pushVertexModel(commands, cloud_matrix);
            Gpu3D::pushPlanet(commands,
                Gpu3D::specularDirection(cloud_matrix * glm::vec4{glm::vec3{0.f}, 1.f}),
                glm::vec4(1.0f), glm::vec4(0.0f), engine->getElapsedTime());
            Gpu3D::bindOneSampler(pass, gpu_texture, sampler);
            planet_mesh[level_of_detail]->renderGpu(pass);
        }
    }

    if (pr.atmosphere_texture != "" && pr.atmosphere_size > 0)
    {
        SDL_GPUDevice* device = sp::gpu::getDevice();
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("billboard");
        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;
        if (device && stages
            && Gpu3D::resolveTexture(device, textureManager.getTexture(pr.atmosphere_texture), gpu_texture, sampler))
        {
            glm::vec4 color(pr.atmosphere_color, pr.atmosphere_size * 2.0f);
            Gpu3D::drawBillboard(device, stages, gpu_texture, sampler,
                glm::vec3(position, pr.distance_from_movement_plane), color, 0.0f, {0.0f, 0.0f}, 0.0f,
                Gpu3D::currentBlend(), Gpu3D::currentDepthWrite());
        }
    }
}
