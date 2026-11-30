#include "engineThrusterEffect.h"

#include "logging.h"
#include "mesh.h"
#include "preferenceManager.h"
#include "resources.h"
#include "shaderRegistry.h"

#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/gpuUniforms.h>
#include <graphics/image.h>
#include <graphics/renderTarget.h>
#include <graphics/texture.h>

#include <SDL3/SDL_gpu.h>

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
    effect.mesh = nullptr;
}

EngineThrusterEffect& EngineThrusterEffect::get()
{
    static EngineThrusterEffect effect;
    return effect;
}

bool EngineThrusterEffect::ensureLoaded()
{
    if (load_attempted) return available;

    load_attempted = true;

    // Don't bother rendering when running headless.
    if (PreferencesManager::get("headless") != "" || !sp::gpu::isAvailable())
        return false;

    // Don't bother rendering if the engineThruster shader or thruster_cone mesh
    // are missing.
    mesh = Mesh::getMesh("mesh/thruster_cone.obj");
    if (!mesh || !GpuShaderRegistry::get("engineThruster"))
    {
        LOG(Warning, "[engineThruster] Failed to load the thruster shader or cone mesh.");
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

    available = true;
    LOG(Info, "[engineThruster] Loaded shader-based engine exhaust.");
    return true;
}

void EngineThrusterEffect::renderInternal(const glm::mat4& model_matrix, const glm::vec3& color, float power, float time, float opacity)
{
    if (!available || !mesh || !noise_texture)
        return;

    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("engineThruster");
    SDL_GPUGraphicsPipeline* pipeline = (device && pass && commands && stages)
        ? Gpu3D::getPipeline(device, stages, &Gpu3D::meshLayout(),
            Gpu3D::Blend::Additive, Gpu3D::DepthWrite::Off, Gpu3D::DepthTest::On,
            Gpu3D::Cull::None, Gpu3D::Topology::Triangles)
        : nullptr;
    if (!pipeline)
        return;

    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    Gpu3D::pushVertexModel(commands, model_matrix);

    sp::gpu::EngineThrusterFragmentUniforms frag{};
    frag.color = glm::vec4(color, 1.0f);
    frag.time = time;
    frag.power = power;
    frag.opacity = opacity;
    SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));

    Gpu3D::bindOneSampler(pass, noise_texture->getGpuTexture(), noise_texture->getGpuSampler());
    mesh->renderGpu(pass);
}
