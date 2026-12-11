#include "engineThrusterEffect.h"

#include "logging.h"
#include "preferenceManager.h"
#include "resources.h"
#include "shaderRegistry.h"
#include "systems/rendering.h"

#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include "mesh.h"
#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/gpuUniforms.h>
#include <graphics/image.h>
#include <graphics/renderTarget.h>
#include <graphics/texture.h>

#include <SDL3/SDL_gpu.h>

#include <cmath>
#include <glm/geometric.hpp>
#include <vector>

namespace
{

void addVertex(std::vector<MeshVertex>& verts, const glm::vec3& position, const glm::vec3& normal, const glm::vec2& uv)
{
    MeshVertex vertex{};
    vertex.position[0] = position.x;
    vertex.position[1] = position.y;
    vertex.position[2] = position.z;
    vertex.normal[0] = normal.x;
    vertex.normal[1] = normal.y;
    vertex.normal[2] = normal.z;
    vertex.uv[0] = uv.x;
    vertex.uv[1] = uv.y;
    vertex.tangent[3] = 1.0f;
    verts.push_back(vertex);
}

void addQuad(std::vector<MeshVertex>& verts, const glm::vec3& bottom_left, const glm::vec3& bottom_right,
    const glm::vec3& top_right, const glm::vec3& top_left, const glm::vec3& normal)
{
    // uv: u along the flame (0 nozzle, 1 tip), v across the plane (0..1)
    addVertex(verts, bottom_left, normal, {0.0f, 0.0f});
    addVertex(verts, bottom_right, normal, {0.0f, 1.0f});
    addVertex(verts, top_right, normal, {1.0f, 1.0f});
    addVertex(verts, bottom_left, normal, {0.0f, 0.0f});
    addVertex(verts, top_right, normal, {1.0f, 1.0f});
    addVertex(verts, top_left, normal, {1.0f, 0.0f});
}

// Thruster flames are four intersecting flame planes around the +X exhaust
// axis, tapering from around half-width 1 at the nozzle to 0.08 at the tip.
void buildFlameGeometry(std::vector<MeshVertex>& verts)
{
    constexpr float tip_width = 0.1f;
    // Add 25% width margin to make up for the soft edge. Emitters that start
    // inside the model might expose this a little bit at the nozzle.
    constexpr float plane_width = 1.25f;
    for (int i = 0; i < 4; ++i)
    {
        float angle = glm::radians(45.0f * float(i));
        glm::vec3 radial{0.0f, std::cos(angle) * plane_width, std::sin(angle) * plane_width};
        glm::vec3 normal = glm::normalize(glm::cross(glm::vec3{1.0f, 0.0f, 0.0f}, radial));
        glm::vec3 nozzle_left = -radial;
        glm::vec3 nozzle_right = radial;
        glm::vec3 tip_right{-1.0f, radial.y * tip_width, radial.z * tip_width};
        glm::vec3 tip_left{-1.0f, -radial.y * tip_width, -radial.z * tip_width};
        addQuad(verts, nozzle_left, nozzle_right, tip_right, tip_left, normal);
    }
}

// Thruster axial glow uses five stacked quads perpendicular to the exhaust axis
// and shouldn't be visible unless the camera's pointing down the "cone" axis.
void buildGlowGeometry(std::vector<MeshVertex>& verts)
{
    glm::vec3 normal{1.0f, 0.0f, 0.0f};
    float width = 1.05f;

    for (int i = 0; i < 5; ++i)
    {
        float x = -0.1f * static_cast<float>(i);
        glm::vec3 corners[4] = {
            {x, -width, -width},
            {x, width, -width},
            {x, width, width},
            {x, -width, width},
        };
        glm::vec2 uvs[4] = {{0.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}};
        const int order[6] = {0, 1, 2, 0, 2, 3};
        for (int tri = 0; tri < 6; ++tri)
            addVertex(verts, corners[order[tri]], normal, uvs[order[tri]]);
        width *= 0.92f;
    }
}

} // namespace

EngineThrusterEffect::EngineThrusterEffect()
{
}

EngineThrusterEffect::~EngineThrusterEffect()
{
}

void EngineThrusterEffect::setEnabled(bool enabled)
{
    get().enabled = enabled;
}

bool EngineThrusterEffect::isEnabled()
{
    return get().enabled;
}

bool EngineThrusterEffect::isActive()
{
    auto& effect = get();
    return effect.enabled && effect.ensureLoaded();
}

void EngineThrusterEffect::render(const glm::mat4& model_matrix, const glm::vec3& color, float power, float time, float opacity)
{
    get().renderInternal(model_matrix, color, power, time, opacity);
}

void EngineThrusterEffect::cleanup()
{
    auto& effect = get();
    effect.available = false;
    effect.load_attempted = false;
    effect.noise_texture.reset();

    if (sp::gpu::isAvailable())
        effect.releaseBuffers(sp::gpu::getDevice());
}

EngineThrusterEffect& EngineThrusterEffect::get()
{
    static EngineThrusterEffect effect;
    return effect;
}

void EngineThrusterEffect::releaseBuffers(SDL_GPUDevice* device)
{
    if (flame_buffer)
    {
        SDL_ReleaseGPUBuffer(device, flame_buffer);
        flame_buffer = nullptr;
        flame_vertex_count = 0;
    }

    if (glow_buffer)
    {
        SDL_ReleaseGPUBuffer(device, glow_buffer);
        glow_buffer = nullptr;
        glow_vertex_count = 0;
    }
}

bool EngineThrusterEffect::ensureLoaded()
{
    if (load_attempted) return available;

    load_attempted = true;

    // Don't bother rendering when running headless.
    if (PreferencesManager::get("headless") != "" || !sp::gpu::isAvailable())
        return false;

    // Don't bother rendering if the engineThruster shader is missing.
    if (!GpuShaderRegistry::get("engineThruster"))
    {
        LOG(Warning, "[engineThruster] Failed to load the thruster shader.");
        return false;
    }

    // Don't bother rendering if the perlin noise texture is missing.
    P<ResourceStream> noise_stream = getResourceStream("perlin_noise.png");
    sp::Image noise_image;
    if (!noise_stream || !noise_image.loadFromStream(noise_stream))
    {
        LOG(Warning, "[engineThruster] Failed to load perlin_noise.png.");
        return false;
    }

    // Tile the perlin noise.
    noise_texture = std::make_unique<sp::BasicTexture>(noise_image);
    noise_texture->setRepeated(true);
    noise_texture->setSmooth(true);

    // Build the flame-plane and axial-glow geometry.
    SDL_GPUDevice* device = sp::gpu::getDevice();
    std::vector<MeshVertex> flame_verts;
    std::vector<MeshVertex> glow_verts;
    buildFlameGeometry(flame_verts);
    buildGlowGeometry(glow_verts);
    flame_buffer = Gpu3D::createStaticBuffer(device, flame_verts.data(),
        static_cast<unsigned int>(flame_verts.size() * sizeof(MeshVertex)), false);
    glow_buffer = Gpu3D::createStaticBuffer(device, glow_verts.data(),
        static_cast<unsigned int>(glow_verts.size() * sizeof(MeshVertex)), false);
    flame_vertex_count = static_cast<unsigned int>(flame_verts.size());
    glow_vertex_count = static_cast<unsigned int>(glow_verts.size());

    if (!flame_buffer || !glow_buffer)
    {
        LOG(Warning, "[engineThruster] Failed to create thruster geometry buffers.");
        releaseBuffers(device);
        return false;
    }

    available = true;

    LOG(Debug, "[engineThruster] Loaded shader-based engine exhaust.");
    return true;
}

void EngineThrusterEffect::renderInternal(const glm::mat4& model_matrix, const glm::vec3& color, float power, float time, float opacity)
{
    if (!available || !flame_buffer || !glow_buffer || !noise_texture) return;

    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("engineThruster");
    SDL_GPUGraphicsPipeline* pipeline = (device && pass && commands && stages)
        ? Gpu3D::getPipeline(device, stages, &Gpu3D::meshLayout(),
            Gpu3D::Blend::Additive, Gpu3D::DepthWrite::Off, Gpu3D::DepthTest::On,
            Gpu3D::Cull::None, Gpu3D::Topology::Triangles)
        : nullptr;
    if (!pipeline) return;

    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    Gpu3D::pushVertexModel(commands, model_matrix);

    // Pass draw mode to the shader in color.a:
    // 0 = flame planes
    // 1 = axial glow
    // Pass perspective/ortho projection type in the padding slot.
    auto draw = [&](SDL_GPUBuffer* buffer, unsigned int vertex_count, float mode)
    {
        sp::gpu::EngineThrusterFragmentUniforms frag{};
        frag.color = glm::vec4(color, mode);
        frag.time = time;
        frag.power = power;
        frag.opacity = opacity;
        frag._pad0 = RenderSystem::current_orthographic ? 1.0f : 0.0f;

        // SDL GPU you're so sweet, thank you sweetie
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
        Gpu3D::bindOneSampler(pass, noise_texture->getGpuTexture(), noise_texture->getGpuSampler());
        SDL_GPUBufferBinding binding{buffer, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
        SDL_DrawGPUPrimitives(pass, vertex_count, 1, 0, 0);
    };

    // Burn baby burn
    draw(flame_buffer, flame_vertex_count, 0.0f);
    draw(glow_buffer, glow_vertex_count, 1.0f);
}
