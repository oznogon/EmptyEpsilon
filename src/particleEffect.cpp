#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/renderTarget.h>
#include <SDL3/SDL_gpu.h>
#include "main.h"
#include "featureDefs.h"
#include "particleEffect.h"
#include "textureManager.h"
#include "tween.h"
#include "systems/rendering.h"

#include <SDL3/SDL.h>

#include <glm/gtx/norm.hpp>
#include <glm/gtc/type_ptr.hpp>

ParticleEngine* ParticleEngine::particleEngine = nullptr;

void ParticleEngine::render(const glm::mat4& projection, const glm::mat4& view)
{
    if (particleEngine)
        particleEngine->doRender(projection, view);
}

void ParticleEngine::update(float delta)
{
    // Update particles, move all freshly expired particles to the end.
    // Update our first_expired entry.
    first_expired = std::partition(std::begin(particles), first_expired, [delta](Particle& p)
    {
        p.life_time += delta;
        return p.life_time <= p.max_life_time;
    });
}

void ParticleEngine::cleanup()
{
    if (particleEngine)
    {
        if (sp::gpu::isAvailable())
        {
            SDL_GPUDevice* device = sp::gpu::getDevice();
            if (particleEngine->gpu_vertex_buffer)
                SDL_ReleaseGPUBuffer(device, particleEngine->gpu_vertex_buffer);
            if (particleEngine->gpu_uv_buffer)
                SDL_ReleaseGPUBuffer(device, particleEngine->gpu_uv_buffer);
            if (particleEngine->gpu_index_buffer)
                SDL_ReleaseGPUBuffer(device, particleEngine->gpu_index_buffer);
        }
        particleEngine = nullptr;
    }
}

void ParticleEngine::spawn(glm::vec3 position, glm::vec3 end_position, glm::vec3 color, glm::vec3 end_color, float size, float end_size, float life_time, bool face_camera)
{
    if (glm::length2(position - camera_position) / (size + end_size) < 0.1f*0.1f)
        return;

    if (!particleEngine)
        particleEngine = new ParticleEngine();

    particleEngine->doSpawn(position, end_position, color, end_color, size, end_size, life_time, face_camera);
}

ParticleEngine::ParticleEngine()
    :first_expired{ std::end(particles) }
{
}


void ParticleEngine::doRender(const glm::mat4& projection, const glm::mat4& view)
{
    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("particles");
    if (!device || !pass || !commands || !stages)
        return;
    if (!gpu_vertex_buffer)
    {
        SDL_GPUBufferCreateInfo vertex_info{};
        vertex_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        vertex_info.size = static_cast<Uint32>(max_vertex_count * sizeof(ParticleData));
        gpu_vertex_buffer = SDL_CreateGPUBuffer(device, &vertex_info);
        SDL_GPUBufferCreateInfo uv_info{};
        uv_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        uv_info.size = static_cast<Uint32>(max_vertex_count * sizeof(glm::vec2));
        gpu_uv_buffer = SDL_CreateGPUBuffer(device, &uv_info);
        SDL_GPUBufferCreateInfo index_info{};
        index_info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
        index_info.size = static_cast<Uint32>(instances_per_draw * elements_per_instance * sizeof(uint16_t));
        gpu_index_buffer = SDL_CreateGPUBuffer(device, &index_info);
        if (!gpu_vertex_buffer || !gpu_uv_buffer || !gpu_index_buffer)
            return;
        std::vector<uint16_t> elements(instances_per_draw * elements_per_instance);
        std::vector<glm::vec2> texcoords(max_vertex_count);
        for (auto quad = 0U; quad < instances_per_draw; ++quad)
        {
            auto base_vertex = static_cast<uint16_t>(vertices_per_instance * quad);
            auto base_element = elements_per_instance * quad;
            elements[base_element + 0] = base_vertex + 0;
            elements[base_element + 1] = base_vertex + 3;
            elements[base_element + 2] = base_vertex + 2;
            elements[base_element + 3] = base_vertex + 0;
            elements[base_element + 4] = base_vertex + 2;
            elements[base_element + 5] = base_vertex + 1;
            texcoords[base_vertex + 0] = {0.f, 1.f};
            texcoords[base_vertex + 1] = {1.f, 1.f};
            texcoords[base_vertex + 2] = {1.f, 0.f};
            texcoords[base_vertex + 3] = {0.f, 0.f};
        }
        if (!sp::gpu::uploadBufferDynamic(device, gpu_uv_buffer, 0, texcoords.data(),
                static_cast<unsigned int>(texcoords.size() * sizeof(glm::vec2))))
            return;
        if (!sp::gpu::uploadBufferDynamic(device, gpu_index_buffer, 0, elements.data(),
                static_cast<unsigned int>(elements.size() * sizeof(uint16_t))))
            return;
        pass = sp::RenderTarget::getGpuPass();
        if (!pass)
            return;
    }

    SDL_GPUGraphicsPipeline* pipeline = Gpu3D::getPipeline(device, stages,
        &Gpu3D::particlesLayout(), Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off,
        Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles);
    SDL_GPUTexture* gpu_texture = nullptr;
    SDL_GPUSampler* sampler = nullptr;
    if (!pipeline || !Gpu3D::resolveTexture(device,
            textureManager.getTexture("particle.png"), gpu_texture, sampler))
        return;
    Gpu3D::pushParticles(commands, projection, view);
    Gpu3D::bindOneSampler(pass, gpu_texture, sampler);

    if (particles_renderdata.size() < max_vertex_count)
        particles_renderdata.resize(max_vertex_count);
    size_t live_particle_count = first_expired - std::begin(particles);
    for (size_t n = 0U; n < live_particle_count;)
    {
        auto instance_count = std::min(live_particle_count - n, instances_per_draw);
        for (auto instance = 0U; instance < instance_count; ++instance)
        {
            const auto& p = particles[n + instance];
            auto position = Tween<glm::vec3>::easeOutQuad(p.life_time, 0, p.max_life_time, p.start.position, p.end.position);
            auto color = Tween<glm::vec3>::easeOutQuad(p.life_time, 0, p.max_life_time, p.start.color, p.end.color);
            auto size = Tween<float>::easeOutQuad(p.life_time, 0, p.max_life_time, p.start.size, p.end.size);

            // Hide particles occluded by nebulae (rendered after the 3D scene, so not covered by cloud billboards)
            if (size > 0.0f && RenderSystem::isOccludedByNebula(glm::vec2(camera_position.x, camera_position.y), glm::vec2(position.x, position.y)))
                size = 0.0f;

            auto base_vertex = vertices_per_instance * instance;
            for (auto v = 0U; v < vertices_per_instance; ++v)
            {
                particles_renderdata[base_vertex + v].position = position;
                particles_renderdata[base_vertex + v].color = color;
                particles_renderdata[base_vertex + v].size = size;
                particles_renderdata[base_vertex + v].face_camera = p.start.face_camera;
            }
        }

        if (!sp::gpu::uploadBufferDynamic(device, gpu_vertex_buffer, 0, particles_renderdata.data(),
                static_cast<unsigned int>(instance_count * vertices_per_instance * sizeof(ParticleData))))
            return;
        pass = sp::RenderTarget::getGpuPass();
        if (!pass)
            return;
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        Gpu3D::bindOneSampler(pass, gpu_texture, sampler);
        SDL_GPUBuffer* vbos[2] = {gpu_vertex_buffer, gpu_uv_buffer};
        Gpu3D::bindBuffersAndDraw(pass, vbos, 2, gpu_index_buffer,
            static_cast<unsigned int>(elements_per_instance * instance_count), 0);
        n += instance_count;
    }
    return;
}

void ParticleEngine::doSpawn(glm::vec3 position, glm::vec3 end_position, glm::vec3 color, glm::vec3 end_color, float size, float end_size, float life_time, bool face_camera)
{
    if (first_expired == std::end(particles))
    {
        // No expired particles - add more.
        constexpr size_t batch_size = 64;
        particles.resize(particles.size() + batch_size);
        first_expired = std::end(particles) - batch_size;
    }

    // Update particle at first_expired.
    first_expired->start.position = position;
    first_expired->end.position = end_position;
    first_expired->start.color = color;
    first_expired->end.color = end_color;
    first_expired->start.size = size;
    first_expired->end.size = end_size;
    first_expired->start.face_camera = face_camera ? 1.0f : 0.0f;
    first_expired->end.face_camera = first_expired->start.face_camera;
    first_expired->life_time = 0.f;
    first_expired->max_life_time = life_time;

    ++first_expired;
}
