#include "systems/rendering.h"
#include "components/rendering.h"
#include "components/radarblock.h"
#include "components/decals.h"
#include "decalRenderer.h"
#include "textureManager.h"
#include "vectorUtils.h"
#include "shaderRegistry.h"
#include "engine.h"
#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/renderTarget.h>
#include <SDL3/SDL_gpu.h>

void renderNebulaGpu(sp::ecs::Entity e, sp::Transform& transform, NebulaRenderer& nr);
void renderExplosionGpu(sp::ecs::Entity e, sp::Transform& transform, ExplosionEffect& ee);
#include "tween.h"
#include "random.h"
#include "components/maneuveringthrusters.h"
#include "components/impulse.h"
#include "dynamicLight.h"
#include <algorithm>
#include <cmath>
#include <utility>

std::vector<RenderSystem::RenderHandler> RenderSystem::render_handlers;
std::function<void()> RenderSystem::post_opaque_render;
std::vector<RenderSystem::NebulaOccluder> RenderSystem::nebula_occluder_cache;

void RenderSystem::refreshNebulaCache()
{
    nebula_occluder_cache.clear();
    glm::vec2 source{ camera_position.x, camera_position.y };

    for (auto [entity, radar_block, transform] : sp::ecs::Query<RadarBlock, sp::Transform>())
    {
        NebulaOccluder occ;
        occ.position = transform.getPosition();
        const float occlusion_radius = radar_block.range * 0.8f;

        if (auto nr = entity.getComponent<NebulaRenderer>())
        {
            const float fade_zone = nr->skybox_fade_distance > 0.0f
                ? nr->skybox_fade_distance
                : 1000.0f;
            const float camera_dist = glm::length(source - occ.position);
            const float transition_start = nr->radius + 1.5f * fade_zone;
            const float transition_end = std::max(0.0f, nr->radius - 0.5f * fade_zone);

            float t = (camera_dist - nr->radius) / (transition_start - nr->radius);
            t = std::clamp(t, 0.0f, 1.0f);
            t = t * t * (3.0f - 2.0f * t);
            occ.occlusion_radius = transition_end * t;
        }
        else
        {
            if (glm::length(source - occ.position) >= occlusion_radius)
                occ.occlusion_radius = occlusion_radius;
            else
                occ.occlusion_radius = 0.0f;
        }

        nebula_occluder_cache.push_back(occ);
    }
}

bool RenderSystem::isOccludedByNebula(glm::vec2 source, glm::vec2 target)
{
    refreshNebulaCache();
    return isOccludedByNebula(source, target, nebula_occluder_cache);
}

bool RenderSystem::isOccludedByNebula(glm::vec2 source, glm::vec2 target, const std::vector<NebulaOccluder>& occluders)
{
    for (const auto& occ : occluders)
    {
        // Target occluded due to being inside occlusion radius.
        if (glm::length2(target - occ.position) < occ.occlusion_radius * occ.occlusion_radius)
            return true;

        // Target occluded due to the line from camera to target passing through
        // the occlusion radius.
        const glm::vec2 diff = target - source;
        const float dist = glm::length(diff);
        if (dist < 0.01f) continue;

        const float f = std::clamp(glm::dot(diff, occ.position - source) / dist, 0.0f, dist);
        const glm::vec2 q = source + diff * (f / dist);

        if (glm::length2(q - occ.position) < occ.occlusion_radius * occ.occlusion_radius)
            return true;
    }

    return false;
}

void RenderSystem::render3D(float aspect, float camera_fov, ProjectionType projection_type, float far_plane, float orthographic_height, bool ignore_nebula_occlusion)
{
    refreshNebulaCache();

    // A top-down orthographic view sees the entire X/Y plane at once. The
    // perspective depth cutoffs and small-object culling below would incorrectly
    // discard objects based on their horizontal distance from the camera.
    const bool top_down_orthographic = projection_type == ProjectionType::Orthographic && camera_pitch >= 89.0f;
    if (top_down_orthographic)
    {
        view_vector = glm::vec2(0.0f);
        cull_near = false;
        cull_far = false;
    }
    else
    {
        view_vector = vec2FromAngle(camera_yaw);
        if (camera_position.z <= 0.0f)
        {
            cull_near = false;
            cull_far = false;
        }
        else
        {
            float near_angle = glm::radians(camera_pitch + camera_fov * 0.5f);
            float far_angle = glm::radians(camera_pitch - camera_fov * 0.5f);
            // Bottom edge past straight-up: nothing hides below the frustum.
            cull_near = (camera_pitch + camera_fov * 0.5f) < 180.f;
            // Top edge at/below horizontal: the far side is unbounded.
            cull_far = (camera_pitch - camera_fov * 0.5f) > 0.0f;
            near_depth_cot = glm::cos(near_angle) / glm::sin(near_angle);
            far_depth_cot = glm::cos(far_angle) / glm::sin(far_angle);
        }
    }
    for (auto& handler : render_handlers) (this->*(handler.func))(handler.rif);

    if (!ignore_nebula_occlusion)
    {
        for (auto& render_list : render_lists)
        {
            for (auto it = render_list.begin(); it != render_list.end(); )
            {
                if (!it->entity.hasComponent<NeverRadarBlocked>()
                    && !it->entity.hasComponent<RadarBlock>()
                    && isOccludedByNebula(glm::vec2(camera_position.x, camera_position.y),
                                          it->transform->getPosition(),
                                          nebula_occluder_cache))
                    it = render_list.erase(it);
                else ++it;
            }
        }
    }

    auto make_projection = [&](float list_far_plane) -> glm::mat4
    {
        if (projection_type == ProjectionType::Orthographic)
        {
            // Use an explicit half-height when provided (top-down map views),
            // otherwise derive it from the camera distance and field of view.
            const float height = orthographic_height > 0.0f
                ? orthographic_height
                : std::max(100.0f, camera_position.z) * glm::tan(glm::radians(camera_fov * 0.5f));
            const float width = height * aspect;
            return glm::ortho(-width, width, -height, height, 1.0f, list_far_plane);
        }
        return glm::perspective(glm::radians(camera_fov), aspect, 1.0f, list_far_plane);
    };

    // Sort all render lists back-to-front once
    for (int n = static_cast<int>(render_lists.size()) - 1; n >= 0; n--)
    {
        auto& render_list = render_lists[n];
        std::sort(render_list.begin(), render_list.end(),
            [](const RenderEntry& a, const RenderEntry& b)
            { return a.depth > b.depth; }
        );
    }

    // Opaque passes (back to front)
    for (int n = static_cast<int>(render_lists.size()) - 1; n >= 0; n--)
    {
        auto& render_list = render_lists[n];
        glm::mat4 projection = make_projection(far_plane * (n + 1));
        // Update projection matrix in shaders.
        ShaderRegistry::updateProjectionView(projection, {});

        Gpu3D::setPassState(Gpu3D::Blend::Opaque, Gpu3D::DepthWrite::On);
        for (auto info : render_list)
        {
            if (!info.transparent)
                info.call_rif(info.rif, info.entity, *info.transform, info.component_ptr);
        }
    }

    // Post-opaque render (particles).
    Gpu3D::setPassState(Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off);
    if (post_opaque_render) post_opaque_render();

    // Transparent effects pass, back to front (beams, explosions, shields,
    // planet atmospheres). These remain behind nebulae, which attenuate them.
    for (int n = static_cast<int>(render_lists.size()) - 1; n >= 0; n--)
    {
        auto& render_list = render_lists[n];
        glm::mat4 projection = make_projection(far_plane * (n + 1));
        ShaderRegistry::updateProjectionView(projection, {});

        Gpu3D::setPassState(Gpu3D::Blend::Additive, Gpu3D::DepthWrite::Off);
        for (auto info : render_list)
        {
            if (info.transparent
                && !info.entity.hasComponent<NebulaRenderer>()
                && !info.entity.hasComponent<BillboardRenderer>())
                info.call_rif(info.rif, info.entity, *info.transform, info.component_ptr);
        }
    }

    // Nebulae and static billboards (black holes, wormholes) are interleaved
    // by depth so a nearer billboard renders in front of a distant nebula,
    // while a farther billboard is still covered by it.
    for (int n = static_cast<int>(render_lists.size()) - 1; n >= 0; n--)
    {
        auto& render_list = render_lists[n];
        glm::mat4 projection = make_projection(far_plane * (n + 1));
        ShaderRegistry::updateProjectionView(projection, {});

        Gpu3D::setPassState(Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off);
        for (auto info : render_list)
        {
            if (info.transparent
                && (info.entity.hasComponent<NebulaRenderer>()
                    || info.entity.hasComponent<BillboardRenderer>()))
                info.call_rif(info.rif, info.entity, *info.transform, info.component_ptr);
        }
    }
}

glm::mat4 calculateModelMatrix(glm::vec2 position, float rotation, glm::vec3 mesh_offset, float scale)
{
    auto model_matrix = glm::translate(glm::identity<glm::mat4>(), glm::vec3{ position.x, position.y, 0.0f });
    model_matrix = glm::rotate(model_matrix, glm::pi<float>(), glm::vec3{ 0.0f, 0.0f, 1.0f });
    model_matrix = glm::rotate(model_matrix, glm::radians(rotation), glm::vec3{ 0.0f, 0.0f, 1.0f });
    model_matrix = glm::translate(model_matrix, mesh_offset);
    model_matrix = glm::scale(model_matrix, glm::vec3{scale});

    return model_matrix;
}

glm::vec3 calculateEngineEmitterPosition(const sp::Transform& transform, const MeshRenderComponent& mrc, const EngineEmitter::Emitter& emitter)
{
    glm::vec3 local_offset = emitter.position;

    if (mrc.bank_angle != 0.0f)
    {
        glm::mat4 bank_matrix = glm::rotate(
            glm::mat4(1.0f),
            glm::radians(-mrc.bank_angle),
            glm::vec3(1.0f, 0.0f, 0.0f)
        );
        local_offset = glm::vec3(bank_matrix * glm::vec4(local_offset, 1.0f));
    }

    return glm::vec3(
        transform.getPosition() + rotateVec2(
            glm::vec2(local_offset.x, local_offset.y),
            transform.getRotation()
        ),
        local_offset.z
    );
}

EngineThrusterScale calculateEngineThrusterScale(ImpulseEngine& impulse, float emitter_scale, float time, float phase_offset)
{
    constexpr float nominal_effectiveness = 1.0f;
    constexpr float nominal_particle_lifetime = 5.0f;

    const float effectiveness = impulse.getSystemEffectiveness();
    const float effectiveness_ratio = effectiveness / nominal_effectiveness;
    // Undersized systems make a thinner plume; excess power makes it longer
    // rather than wider than the nominal engine radius.
    const float radius_factor = std::clamp(effectiveness_ratio, 0.0f, 1.0f);
    const float length_factor = std::max(effectiveness_ratio, 1.0f);
    const float nominal_radius = 0.5f * std::abs(emitter_scale) * std::abs(impulse.actual);

    float opacity = 1.0f;
    if (impulse.health_max > 0.0f)
    {
        const float damage = std::clamp((impulse.health_max - impulse.health) / impulse.health_max, 0.0f, 1.0f);
        if (damage > 0.0f)
        {
            const auto random_unit = [](float seed)
            {
                const float value = std::sin(seed * 12.9898f + 4.1414f) * 43758.5453f;
                return value - std::floor(value);
            };
            const float rate_variation = 0.75f + 0.5f * random_unit(phase_offset);
            const float intensity_variation = 0.75f + 0.5f * random_unit(phase_offset + 19.19f);
            const float flicker_rate = (3.0f + damage * 4.0f) * rate_variation;
            const float flicker = std::pow(std::max(0.0f, std::sin((time + phase_offset) * flicker_rate)), 8.0f);
            opacity = 1.0f - damage * flicker * 0.4f * intensity_variation;
        }
    }

    return {
        nominal_radius * radius_factor,
        6.0f * nominal_radius * length_factor,
        nominal_particle_lifetime * length_factor,
        std::max(effectiveness_ratio, 1.0f),
        opacity
    };
}

ShaderRegistry::Shaders lookUpShaderId(MeshRenderComponent& mrc, bool use_normal_map, bool has_base_texture)
{
    const bool use_normal = use_normal_map && mrc.getNormalTexture();
    const bool use_specular = mrc.getSpecularTexture();
    const bool use_illumination = mrc.getIlluminationTexture();
    auto shader_id = ShaderRegistry::Shaders::Object;
    if (use_normal)
    {
        if (has_base_texture && use_specular && use_illumination)
            shader_id = ShaderRegistry::Shaders::ObjectSpecularIlluminationNormal;
        else if (has_base_texture && use_specular)
            shader_id = ShaderRegistry::Shaders::ObjectSpecularNormal;
        else if (has_base_texture && use_illumination)
            shader_id = ShaderRegistry::Shaders::ObjectIlluminationNormal;
        else
            shader_id = ShaderRegistry::Shaders::ObjectNormal;
    }
    else
    {
        if (has_base_texture && use_specular && use_illumination)
            shader_id = ShaderRegistry::Shaders::ObjectSpecularIllumination;
        else if (has_base_texture && use_specular)
            shader_id = ShaderRegistry::Shaders::ObjectSpecular;
        else if (has_base_texture && use_illumination)
            shader_id = ShaderRegistry::Shaders::ObjectIllumination;
    }

    return shader_id;
}

namespace
{
// Binds mesh textures at the fixed sampler slots the object shader declares
// (base=0, specular=1, illumination=2, normal=3). Missing optional maps fall
// back to the base texture so no slot is left stale: the active shader variant
// is selected by texture presence (lookUpShaderId), so it only ever samples
// slots holding the real texture; filler bindings land on undeclared slots.
// Returns the sampler count, or 0 when the mandatory base map is missing.
unsigned int bindMeshTexturesGpu(MeshRenderComponent& mrc, SDL_GPURenderPass* pass,
    SDL_GPUTexture* out_textures[4], SDL_GPUSampler*& out_sampler,
    sp::Texture* base_texture, bool use_mipmaps)
{
    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPUTexture* base = nullptr;
    if (!Gpu3D::resolveTexture(device, base_texture, base, out_sampler, use_mipmaps) || !base)
        return 0;
    out_textures[0] = base;
    sp::Texture* maps[3] = {mrc.getSpecularTexture(), mrc.getIlluminationTexture(), mrc.getNormalTexture()};
    for (unsigned int n = 0; n < 3; n++)
    {
        sp::Texture* tex = maps[n] ? maps[n] : base_texture;
        SDL_GPUTexture* gpu = nullptr;
        SDL_GPUSampler* sampler = nullptr;
        if (!Gpu3D::resolveTexture(device, tex, gpu, sampler, use_mipmaps) || !gpu)
            return 0;
        out_textures[n + 1] = gpu;
    }
    Gpu3D::bindSamplers(pass, out_textures, out_sampler, 4);
    return 4;
}

void drawMeshGpu(MeshRenderComponent& mrc, ShaderRegistry::Shaders shader_id,
    const glm::mat4& model_matrix, Gpu3D::Blend blend, Gpu3D::DepthWrite depth_write,
    const glm::vec4& illumination_modulation, float time, const MeshDrawOptions* options)
{
    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
    if (!device || !pass || !commands)
        return;
    const sp::gpu::ShaderStages* stages =
        GpuShaderRegistry::get(Gpu3D::shaderName(static_cast<int>(shader_id)));
    const Gpu3D::Cull cull = (options && !options->cull_backfaces)
        ? Gpu3D::Cull::None : Gpu3D::Cull::Back;
    const Gpu3D::DepthTest depth_test = (options && options->disable_depth_test)
        ? Gpu3D::DepthTest::Off : Gpu3D::DepthTest::On;
    SDL_GPUGraphicsPipeline* pipeline = stages ? Gpu3D::getPipeline(device, stages,
        &Gpu3D::meshLayout(), blend, depth_write, depth_test,
        cull, Gpu3D::Topology::Triangles) : nullptr;
    if (!pipeline)
        return;
    Mesh* mesh = mrc.getMesh();
    if (!mesh)
        return;
    sp::Texture* base_texture = (options && options->base_texture)
        ? options->base_texture : mrc.getTexture();
    const bool use_mipmaps = !options || options->use_mipmaps;
    SDL_GPUTexture* textures[4]{};
    SDL_GPUSampler* sampler = nullptr;
    // Bind the pipeline before the samplers: SDL's WebGPU backend clears the
    // render-pass bindings on every pipeline bind, and it derives the pipeline
    // layout from the bindings present at the first draw. Samplers bound first
    // are wiped, leaving fragment group 2 out of the layout and invalidating
    // the pipeline (the 3D viewport then renders nothing).
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    if (!bindMeshTexturesGpu(mrc, pass, textures, sampler, base_texture, use_mipmaps))
        return;
    Gpu3D::pushVertexModel(commands, model_matrix);
    if (options && options->override_light_directions)
    {
        Gpu3D::pushObject(commands, options->ambient_light_direction,
            options->specular_light_direction, time, illumination_modulation);
    }
    else
    {
        auto modeldata_matrix = glm::rotate(model_matrix, glm::radians(180.0f), glm::vec3{0.0f, 0.0f, 1.0f});
        modeldata_matrix = glm::scale(modeldata_matrix, glm::vec3{mrc.scale});
        glm::vec3 target = modeldata_matrix * glm::vec4{glm::vec3{0.0f}, 1.0f};
        Gpu3D::pushObject(commands, Gpu3D::ambientDirection(target),
            Gpu3D::specularDirection(target), time, illumination_modulation);
    }
    mesh->renderGpu(pass);
}
}

void MeshRenderSystem::update(float delta)
{
    // Update banking angle for all physics entities that have maneuvering
    // thrusters.
    for (auto [entity, mrc, transform, physics, maneuvering] : sp::ecs::Query<MeshRenderComponent, sp::Transform, sp::Physics, ManeuveringThrusters>())
    {
        float target_bank_angle = 0.0f;
        target_bank_angle = std::clamp(physics.getAngularVelocity(), -4.0f, 4.0f);
        mrc.bank_angle = mrc.bank_angle * 0.97f + target_bank_angle * 0.03f;
    }
}

void MeshRenderSystem::render3D(sp::ecs::Entity e, sp::Transform& transform, MeshRenderComponent& mrc)
{
    auto model_matrix = calculateModelMatrix(
        transform.getPosition(),
        transform.getRotation(),
        mrc.mesh_offset,
        mrc.scale
    );

    // Bank slightly around forward axis while rotating.
    if (mrc.bank_angle != 0.0f)
    {
        model_matrix = glm::rotate(
            model_matrix,
            glm::radians(mrc.bank_angle),
            glm::vec3{1.0f, 0.0f, 0.0f}
        );
    }

    drawMeshGpu(mrc, lookUpShaderId(mrc), model_matrix,
        Gpu3D::currentBlend(), Gpu3D::currentDepthWrite(),
        mrc.illumination_modulation, engine->getElapsedTime(), nullptr);

    if (auto decals = e.getComponent<DecalComponent>())
        DecalRenderer::renderMeshDecals(model_matrix, mrc.getMesh(), decals->decals);
}

void renderMeshGpu(MeshRenderComponent& mrc, const glm::mat4& model_matrix,
    int blend, int depth_write, float time, const MeshDrawOptions* options)
{
    sp::Texture* base_texture = (options && options->base_texture)
        ? options->base_texture : mrc.getTexture();
    const bool use_normal_map = !options || options->use_normal_map;
    drawMeshGpu(mrc, lookUpShaderId(mrc, use_normal_map, base_texture != nullptr), model_matrix,
        static_cast<Gpu3D::Blend>(blend), static_cast<Gpu3D::DepthWrite>(depth_write),
        mrc.illumination_modulation, time, options);
}

void NebulaRenderSystem::update(float delta)
{
}

void NebulaRenderSystem::render3D(sp::ecs::Entity e, sp::Transform& transform, NebulaRenderer& nr)
{
    renderNebulaGpu(e, transform, nr);
}

// GPU nebula path: same cloud/light math, billboard quads via drawQuad.
void renderNebulaGpu(sp::ecs::Entity e, sp::Transform& transform, NebulaRenderer& nr)
{
    nr.generateCloudsFromSeed();
    if (nr.clouds.empty()) return;

    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("billboard");
    if (!device || !pass || !stages)
        return;

    glm::vec2 nebula_pos = transform.getPosition();
    float dist_to_center = glm::length(nebula_pos - glm::vec2{camera_position.x, camera_position.y});
    float shell_alpha = dist_to_center <= nr.radius
        ? 1.0f
        : nr.radius / dist_to_center;
    const float cloud_density = std::max(0.0f, nr.cloud_density);

    auto drawBillboardAt = [&](const glm::vec3& center,
        float rotation, sp::Texture* texture, const glm::vec4& color, float light,
        const glm::vec2& proximity_fade)
    {
        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;
        if (!Gpu3D::resolveTexture(device, texture, gpu_texture, sampler))
            return;
        Gpu3D::drawBillboard(device, stages, gpu_texture, sampler, center, color,
            light, proximity_fade, rotation, Gpu3D::currentBlend(), Gpu3D::currentDepthWrite());
    };

    const auto& lights = DynamicLightManager::getLights();
    glm::vec3 ring_center = glm::vec3(nebula_pos.x, nebula_pos.y, 0.0f);
    auto insideNebula = [&](const glm::vec2& light_pos_2d) {
        return glm::length(light_pos_2d - nebula_pos) <= nr.radius;
    };

    // Fade billboards out as the visibility origin approaches them (mirrors GL).
    const glm::vec2 proximity_fade{nr.visibility_distance * 0.1f, nr.visibility_distance * 0.33f};

    // Seeded clouds carry their own random rotation; clouds supplied directly
    // by scripts fall back to a deterministic angle derived from the offset.
    auto cloudRotation = [](const NebulaRenderer::Cloud& cloud)
    {
        if (cloud.rotation >= 0.0f) return cloud.rotation;
        return glm::mod(cloud.offset.x * 1.73f + cloud.offset.y * 3.14f, 360.0f);
    };

    if (shell_alpha > 0.001f)
    {
        for (int v = 0; v < 6; v++)
        {
            int tex_idx = v % static_cast<int>(nr.clouds.size());
            auto& cloud = nr.clouds[tex_idx];
            float volume_size = nr.radius * (0.3f + v * 0.15f);
            float volume_alpha = shell_alpha * 0.8f * (1.0f - v * 0.16f) * cloud_density;

            float ring_light = 0.0f;
            for (const auto& light : lights)
            {
                glm::vec2 light_pos_2d{light.position.x, light.position.y};
                if (!insideNebula(light_pos_2d))
                    continue;
                float dist_to_ring = std::abs(glm::length(light.position - ring_center) - volume_size);
                if (dist_to_ring < light.radius)
                {
                    float atten = 1.0f - dist_to_ring / light.radius;
                    ring_light += light.intensity * atten * atten;
                }
            }
            ring_light = std::min(ring_light, 1.0f);
            float volume_color_val = 0.25f + ring_light * 0.5f;

            // Load the cloud texture, or skip if we can't.
            if (!cloud.texture.ptr)
                cloud.texture.ptr = textureManager.getTexture(cloud.texture.name);
            if (!cloud.texture.ptr) continue;

            float rotation = glm::mod(cloudRotation(cloud) + v * 59.0f, 360.0f);
            drawBillboardAt(ring_center, glm::radians(rotation), cloud.texture.ptr,
                glm::vec4(volume_color_val, volume_alpha, 0.0f, volume_size), ring_light, proximity_fade);
        }
    }

    // Precompute sort keys, and drop clouds that are behind the camera or well
    // outside the viewport.
    const glm::mat4 view_projection = ShaderRegistry::getActiveProjection() * ShaderRegistry::getActiveView();
    std::vector<std::pair<float, int>> sorted_clouds;
    sorted_clouds.reserve(nr.clouds.size());
    for (int i = 0; i < static_cast<int>(nr.clouds.size()); i++)
    {
        glm::vec3 pos = ring_center + glm::vec3(nr.clouds[i].offset.x, nr.clouds[i].offset.y, 0.0f);
        glm::vec4 clip = view_projection * glm::vec4(pos, 1.0f);
        if (clip.w <= 0.0f)
            continue;
        glm::vec3 ndc = glm::vec3(clip) / clip.w;
        // Large screen-space margin to avoid popping partially visible clouds.
        const float margin = 2.0f * nr.clouds[i].size / std::max(clip.w, 1.0f);
        if (ndc.x < -1.0f - margin || ndc.x > 1.0f + margin
            || ndc.y < -1.0f - margin || ndc.y > 1.0f + margin)
            continue;
        sorted_clouds.emplace_back(glm::length2(camera_position - pos), i);
    }
    std::sort(sorted_clouds.begin(), sorted_clouds.end(),
        [](const auto& a, const auto& b) { return a.first > b.first; });

    for (const auto& entry : sorted_clouds)
    {
        const int idx = entry.second;
        auto& cloud = nr.clouds[idx];
        glm::vec3 cloud_pos = ring_center + glm::vec3(cloud.offset.x, cloud.offset.y, 0.0f);

        float per_cloud_alpha = 0.6f * shell_alpha * cloud_density;
        if (per_cloud_alpha <= 0.0f)
            continue;

        const float rotation = cloudRotation(cloud);

        if (!cloud.texture.ptr)
            cloud.texture.ptr = textureManager.getTexture(cloud.texture.name);
        if (!cloud.texture.ptr)
            continue;

        float cloud_light = 0.0f;
        for (const auto& light : lights)
        {
            glm::vec2 light_pos_2d{light.position.x, light.position.y};
            if (!insideNebula(light_pos_2d))
                continue;
            const float dist = glm::length(cloud_pos - light.position);
            if (dist < light.radius)
            {
                float atten = 1.0f - dist / light.radius;
                cloud_light += light.intensity * atten * atten;
            }
        }
        cloud_light = std::min(cloud_light, 1.0f);
        float color_val = std::min(0.8f + cloud_light * 0.3f, 1.0f);
        drawBillboardAt(cloud_pos, glm::radians(rotation), cloud.texture.ptr,
            glm::vec4(color_val, per_cloud_alpha, 0.0f, cloud.size), cloud_light, proximity_fade);
    }
}

void ExplosionRenderSystem::update(float delta)
{
    for (auto [entity, ee] : sp::ecs::Query<ExplosionEffect>())
    {
        ee.lifetime -= delta;
        if (ee.lifetime < 0.0f) entity.destroy();
    }
}

void ExplosionRenderSystem::renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity entity, glm::vec2 screen_position, float scale, float rotation, ExplosionEffect& explosion)
{
    if (!explosion.radar) return;

    // Fade alpha over lifetime
    uint8_t alpha = static_cast<uint8_t>(64.0f * explosion.lifetime / ExplosionEffect::max_lifetime);

    // Draw electrical/EMP explosions blue, rest red
    renderer.fillCircle(screen_position, explosion.size * scale, explosion.electrical ? glm::u8vec4(0, 0, 255, alpha) : glm::u8vec4(255, 0, 0, alpha));
}

void ExplosionRenderSystem::render3D(sp::ecs::Entity e, sp::Transform& transform, ExplosionEffect& ee)
{
    renderExplosionGpu(e, transform, ee);
}

// GPU explosion path: opaque noise sphere (+ inner shell when electrical),
// alpha fire ring, additive billboard particles.
void renderExplosionGpu(sp::ecs::Entity e, sp::Transform& transform, ExplosionEffect& ee)
{
    float f = (1.0f - (ee.lifetime / ee.max_lifetime));
    float scale;

    if (f < 0.2f)
    {
        scale = (f / 0.2f);
        if (ee.electrical) scale *= 0.8f;
    }
    else
    {
        if (ee.electrical)
            scale = Tween<float>::easeOutQuad(f, 0.2f, 1.0f, 0.8f, 1.0f);
        else scale = Tween<float>::easeOutQuad(f, 0.2f, 1.0f, 1.0f, 1.3f);
    }

    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
    if (!device || !pass || !commands)
        return;

    auto position = transform.getPosition();
    auto rotation = transform.getRotation();
    auto model_matrix = glm::translate(glm::identity<glm::mat4>(), glm::vec3{position.x, position.y, 0.f});
    model_matrix = glm::rotate(model_matrix, glm::radians(rotation), glm::vec3{0.f, 0.f, 1.f});
    auto explosion_matrix = glm::scale(model_matrix, glm::vec3(scale * ee.size));
    float time = engine->getElapsedTime() + e.getIndex() * 1.771f;

    auto drawSphere = [&](const glm::mat4& matrix) {
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("explosion");
        SDL_GPUGraphicsPipeline* pipeline = stages ? Gpu3D::getPipeline(device, stages,
            &Gpu3D::meshLayout(), Gpu3D::Blend::Opaque, Gpu3D::DepthWrite::On,
            Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles) : nullptr;
        if (!pipeline)
            return;
        sp::Texture* texture = textureManager.getTexture(
            ee.electrical ? "texture/electric_sphere_texture.png" : "texture/explosion.png");
        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;
        if (!Gpu3D::resolveTexture(device, texture, gpu_texture, sampler))
            return;
        Mesh* m = Mesh::getMesh("mesh/sphere.obj");
        if (!m)
            return;
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        Gpu3D::pushExplosion(commands, matrix, time, glm::vec4(1.0f, 1.0f, 1.0f, f));
        Gpu3D::bindOneSampler(pass, gpu_texture, sampler);
        m->renderGpu(pass);
    };
    drawSphere(explosion_matrix);
    if (ee.electrical)
        drawSphere(glm::scale(explosion_matrix, glm::vec3(0.5f)));

    // Shared split buffers for the ring + billboard quads below.
    if (!ee.gpu_vertex_buffer)
    {
        for (int n = 0; n < ee.particle_count; n++)
            ee.particle_directions[n] = glm::normalize(
                glm::vec3(random(-1, 1), random(-1, 1), random(-1, 1))) * random(0.8f, 1.2f);
        SDL_GPUBufferCreateInfo vertex_info{};
        vertex_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        vertex_info.size = static_cast<Uint32>(ee.max_quad_count * 4 * sizeof(glm::vec3));
        ee.gpu_vertex_buffer = SDL_CreateGPUBuffer(device, &vertex_info);
        SDL_GPUBufferCreateInfo uv_info{};
        uv_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        uv_info.size = static_cast<Uint32>(ee.max_quad_count * 4 * sizeof(glm::vec2));
        ee.gpu_uv_buffer = SDL_CreateGPUBuffer(device, &uv_info);
        SDL_GPUBufferCreateInfo index_info{};
        index_info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
        index_info.size = static_cast<Uint32>(ee.max_quad_count * 6 * sizeof(uint16_t));
        ee.gpu_index_buffer = SDL_CreateGPUBuffer(device, &index_info);
        std::vector<glm::vec2> texcoords(ee.max_quad_count * 4);
        std::vector<uint16_t> indices(ee.max_quad_count * 6);
        for (auto i = 0U; i < ee.max_quad_count; ++i)
        {
            auto quad_offset = 4 * i;
            texcoords[quad_offset + 0] = {0.f, 1.f};
            texcoords[quad_offset + 1] = {1.f, 1.f};
            texcoords[quad_offset + 2] = {1.f, 0.f};
            texcoords[quad_offset + 3] = {0.f, 0.f};
            indices[6 * i + 0] = quad_offset + 0;
            indices[6 * i + 1] = quad_offset + 2;
            indices[6 * i + 2] = quad_offset + 1;
            indices[6 * i + 3] = quad_offset + 0;
            indices[6 * i + 4] = quad_offset + 3;
            indices[6 * i + 5] = quad_offset + 2;
        }
        if (!sp::gpu::uploadBufferDynamic(device, ee.gpu_uv_buffer, 0,
                texcoords.data(), static_cast<unsigned int>(texcoords.size() * sizeof(glm::vec2))))
            return;
        if (!sp::gpu::uploadBufferDynamic(device, ee.gpu_index_buffer, 0,
                indices.data(), static_cast<unsigned int>(indices.size() * sizeof(uint16_t))))
            return;
        pass = sp::RenderTarget::getGpuPass();
        if (!pass)
            return;
    }
    std::vector<glm::vec3> vertices(4 * ee.max_quad_count);

    // Fire ring (non-electrical only).
    if (!ee.electrical)
    {
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("basic");
        SDL_GPUGraphicsPipeline* pipeline = stages ? Gpu3D::getPipeline(device, stages,
            &Gpu3D::splitQuadLayout(), Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off,
            Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles) : nullptr;
        if (pipeline)
        {
            sp::Texture* texture = textureManager.getTexture("texture/fire_ring.png");
            SDL_GPUTexture* gpu_texture = nullptr;
            SDL_GPUSampler* sampler = nullptr;
            if (Gpu3D::resolveTexture(device, texture, gpu_texture, sampler))
            {
                float fire_val = Tween<float>::easeInQuartic(f, 0.0f, 1.0f, 1.0f, 0.0f);
                auto ring_matrix = glm::scale(explosion_matrix, glm::vec3(1.5f));
                vertices[0] = glm::vec3(-1, -1, 0);
                vertices[1] = glm::vec3(1, -1, 0);
                vertices[2] = glm::vec3(1, 1, 0);
                vertices[3] = glm::vec3(-1, 1, 0);
                if (sp::gpu::uploadBufferDynamic(device, ee.gpu_vertex_buffer, 0,
                        vertices.data(), 4 * sizeof(glm::vec3)))
                {
                    pass = sp::RenderTarget::getGpuPass();
                    if (pass)
                    {
                        SDL_BindGPUGraphicsPipeline(pass, pipeline);
                        Gpu3D::pushVertexModel(commands, ring_matrix);
                        Gpu3D::pushBasic(commands, glm::vec4(fire_val, fire_val, fire_val, fire_val));
                        Gpu3D::bindOneSampler(pass, gpu_texture, sampler);
                        SDL_GPUBuffer* vbos[2] = {ee.gpu_vertex_buffer, ee.gpu_uv_buffer};
                        Gpu3D::bindBuffersAndDraw(pass, vbos, 2, ee.gpu_index_buffer, 6, 4);
                    }
                }
            }
        }
    }

    // Billboard particles (additive).
    {
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("billboard");
        SDL_GPUGraphicsPipeline* pipeline = stages ? Gpu3D::getPipeline(device, stages,
            &Gpu3D::splitQuadLayout(), Gpu3D::Blend::Additive, Gpu3D::DepthWrite::Off,
            Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles) : nullptr;
        if (pipeline)
        {
            sp::Texture* texture = textureManager.getTexture("particle.png");
            SDL_GPUTexture* gpu_texture = nullptr;
            SDL_GPUSampler* sampler = nullptr;
            if (Gpu3D::resolveTexture(device, texture, gpu_texture, sampler))
            {
                scale = Tween<float>::easeInCubic(f, 0.f, 1.f, 0.3f, 5.0f);
                float r = Tween<float>::easeInQuad(f, 0.f, 1.f, 1.0f, 0.0f);
                float g = Tween<float>::easeOutQuad(f, 0.f, 1.f, 1.0f, 0.0f);
                float b = Tween<float>::easeOutQuad(f, 0.f, 1.f, 1.0f, 0.0f);
                if (ee.electrical)
                {
                    scale = Tween<float>::easeInCubic(f, 0.f, 1.f, 0.3f, 3.0f);
                    r = Tween<float>::easeOutQuad(f, 0.f, 1.f, 1.0f, 0.0f);
                    g = Tween<float>::easeOutQuad(f, 0.f, 1.f, 1.0f, 0.0f);
                    b = Tween<float>::easeInQuad(f, 0.f, 1.f, 1.0f, 0.0f);
                }
                const size_t quad_count = ee.max_quad_count;
                // Uniforms persist across pass splits (same command buffer).
                Gpu3D::pushBillboard(commands, model_matrix,
                    glm::vec4(r, g, b, ee.size / 32.0f), 0.0f, {0.0f, 0.0f});
                for (size_t n = 0; n < static_cast<size_t>(ee.particle_count);)
                {
                    auto active_quads = std::min(quad_count, static_cast<size_t>(ee.particle_count) - n);
                    for (auto p = 0U; p < active_quads; ++p)
                    {
                        glm::vec3 v = ee.particle_directions[n + p] * scale * ee.size;
                        vertices[4 * p + 0] = v;
                        vertices[4 * p + 1] = v;
                        vertices[4 * p + 2] = v;
                        vertices[4 * p + 3] = v;
                    }
                    if (!sp::gpu::uploadBufferDynamic(device, ee.gpu_vertex_buffer, 0,
                            vertices.data(), static_cast<unsigned int>(active_quads * 4 * sizeof(glm::vec3))))
                        return;
                    pass = sp::RenderTarget::getGpuPass();
                    if (!pass)
                        return;
                    // The upload split the pass: re-bind everything for the new pass.
                    SDL_BindGPUGraphicsPipeline(pass, pipeline);
                    Gpu3D::bindOneSampler(pass, gpu_texture, sampler);
                    SDL_GPUBuffer* vbos[2] = {ee.gpu_vertex_buffer, ee.gpu_uv_buffer};
                    Gpu3D::bindBuffersAndDraw(pass, vbos, 2, ee.gpu_index_buffer,
                        static_cast<unsigned int>(6 * active_quads), 0);
                    n += active_quads;
                }
            }
        }
    }
}

void BillboardRenderSystem::update(float delta)
{
}

void BillboardRenderSystem::render3D(sp::ecs::Entity e, sp::Transform& transform, BillboardRenderer& bbr)
{
    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("billboard");
    if (!device || !pass || !commands || !stages)
        return;
    auto position = transform.getPosition();
    auto rotation = transform.getRotation();
    auto model_matrix = glm::translate(glm::identity<glm::mat4>(), glm::vec3{position.x, position.y, 0.f});
    model_matrix = glm::rotate(model_matrix, glm::radians(rotation), glm::vec3{0.0f, 0.0f, 1.f});

    SDL_GPUTexture* gpu_texture = nullptr;
    SDL_GPUSampler* sampler = nullptr;
    if (!Gpu3D::resolveTexture(device, textureManager.getTexture(bbr.texture), gpu_texture, sampler))
        return;
    Gpu3D::drawBillboard(device, stages, gpu_texture, sampler,
        glm::vec3(transform.getPosition(), 0.0f),
        glm::vec4(1.0f, 1.0f, 1.0f, bbr.size), 0.0f, {0.0f, 0.0f},
        glm::radians(rotation), Gpu3D::Blend::Alpha, Gpu3D::currentDepthWrite());
}
