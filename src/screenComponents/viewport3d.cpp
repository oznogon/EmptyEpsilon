#include "viewport3d.h"
#include <ecs/query.h>
#include "math/centerOfMass.h"
#include "tween.h"
#include "dynamicLight.h"
#include "main.h"
#include "playerInfo.h"
#include "gameGlobalInfo.h"
#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/renderTarget.h>
#include <SDL3/SDL_gpu.h>
#include "soundManager.h"
#include "textureManager.h"
#include "random.h"
#include "preferenceManager.h"
#include "particleEffect.h"
#include "engineThrusterEffect.h"
#include "shaderRegistry.h"
#include "decalRenderer.h"
#include "singularityRenderer.h"
#include "systems/engineThruster.h"

#include "components/collision.h"
#include "components/target.h"
#include "components/hull.h"
#include "components/rendering.h"
#include "components/impulse.h"
#include "components/name.h"
#include "components/zone.h"
#include "components/beamweapon.h"
#include "components/utilityBeam.h"
#include "components/shields.h"

#include "systems/rendering.h"

#include <glm/glm.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <algorithm>
#include <vector>

static std::unordered_map<string, std::unique_ptr<Gpu3D::GpuCubemap>> skybox_gpu_textures;
// Spacedust constants
// Dimensions of the box containing the dust field. The shader wraps dust within
// this box around the camera to appear infinite.
static const glm::vec3 SPACEDUST_BOX_SIZE{2000.0f, 2000.0f, 1600.0f};
// Fade ranges to prevent dust from suddenly popping in/out of view.
static constexpr float SPACEDUST_NEAR_FADE_START = 100.0f;
static constexpr float SPACEDUST_NEAR_FADE_END = 220.0f;
static constexpr float SPACEDUST_FAR_FADE_START = 500.0f;
static constexpr float SPACEDUST_FAR_FADE_END = 800.0f;
// A fake "exposure" time for dust to prevent frame-rate jumps from changing
// dust streak appearances.
static constexpr float SPACEDUST_EXPOSURE = 0.02f;
// Minimum and maximum rendered dust streak size in pixels. The minimum size
// prevents head-on dust particles from disappearing, the maximum size prevents
// streaks from overwhelming the viewport at high rates of speed.
static constexpr float SPACEDUST_MIN_STREAK_PIXELS = 2.0f;
static constexpr float SPACEDUST_MAX_STREAK_PIXELS = 64.0f;
// Thresholds to detect when the camera position or rotation has suddenly
// changed, typically in a camera transition.
static constexpr float SPACEDUST_MAX_CAMERA_JUMP = 1500.0f;
static const float SPACEDUST_MAX_ROTATION_JUMP = glm::radians(30.0f);

static float viewRotationAngle(const glm::mat4& a, const glm::mat4& b)
{
    const glm::mat3 relative = glm::transpose(glm::mat3(a)) * glm::mat3(b);
    const float trace = relative[0][0] + relative[1][1] + relative[2][2];
    return glm::acos(glm::clamp((trace - 1.0f) * 0.5f, -1.0f, 1.0f));
}

static glm::vec3 wrapCameraPosition(const glm::vec3& position)
{
    const glm::dvec3 box(SPACEDUST_BOX_SIZE);
    const glm::dvec3 value(position);
    return glm::vec3(value - glm::floor(value / box) * box);
}


GuiViewport3D::GuiViewport3D(GuiContainer* owner, string id)
: GuiElement(owner, id), singularity_context(SingularityRenderPass::createContext())
{
    // Guard against invalid pref values.
    base_fov = PreferencesManager::get("main_screen_camera_fov", "60").toFloat();
    if (base_fov == 0.0f) base_fov = 60.0f;

    // Clamp base field of vision to 30-140 deg. range.
    base_fov = std::clamp(base_fov, 30.0f, 140.0f);

    // Load the cube geometry for the starbox.
    /*
           .2------6
         .' |    .'|
        3---+--7'  |
        |   |  |   |
        |  .0--+---4
        |.'    | .'
        1------5'
    */
    std::array<glm::vec3, 8> positions{
        // Left face
        glm::vec3{-1.f, -1.f, -1.f}, // 0
        glm::vec3{-1.f, -1.f, 1.f},  // 1
        glm::vec3{-1.f, 1.f, -1.f},  // 2
        glm::vec3{-1.f, 1.f, 1.f},   // 3

        // Right face
        glm::vec3{1.f, -1.f, -1.f},  // 4
        glm::vec3{1.f, -1.f, 1.f},   // 5
        glm::vec3{1.f, 1.f, -1.f},   // 6
        glm::vec3{1.f, 1.f, 1.f},    // 7
    };

    constexpr std::array<uint16_t, 6 * 6> elements{
        2, 6, 4, 4, 0, 2, // Back
        3, 2, 0, 0, 1, 3, // Left
        6, 7, 5, 5, 4, 6, // Right
        7, 3, 1, 1, 5, 7, // Front
        6, 2, 3, 3, 7, 6, // Top
        0, 4, 5, 5, 1, 0, // Bottom
    };

    // Upload to GPU.
    if (sp::gpu::isAvailable())
    {
        gpu_starbox_vertex = Gpu3D::createStaticBuffer(sp::gpu::getDevice(), positions.data(),
            static_cast<unsigned int>(positions.size() * sizeof(glm::vec3)), false);
        gpu_starbox_index = Gpu3D::createStaticBuffer(sp::gpu::getDevice(), elements.data(),
            static_cast<unsigned int>(elements.size() * sizeof(uint16_t)), true);
    }

    // Setup spacedust.
    // Each dust particle consists of:
    // - a worldspace position (Vector3f)
    // - a sign value (single byte, passed as float)
    //
    // The particle position is a seed within the dust field. The shader wraps
    // it around the camera, so the positions never change.
    //
    // Both "arrays" are maintained separately:
    // - The signs are stable (which "end" of the line we're on)
    // - Positions are static
    //
    // Each particle occupies 2 * 16B, assuming tight packing.
    std::vector<glm::vec3> dust_positions(2 * spacedust_particle_count);
    std::array<float, 2 * spacedust_particle_count> signs;

    for (auto n = 0U; n < spacedust_particle_count; ++n)
    {
        glm::vec3 dust_position(
            random(0.0f, SPACEDUST_BOX_SIZE.x),
            random(0.0f, SPACEDUST_BOX_SIZE.y),
            random(0.0f, SPACEDUST_BOX_SIZE.z)
        );
        dust_positions[2 * n] = dust_position;
        dust_positions[2 * n + 1] = dust_position;

        signs[2 * n] = -1.0f;
        signs[2 * n + 1] = 1.0f;
    }

    if (sp::gpu::isAvailable())
    {
        gpu_spacedust_buffer = Gpu3D::createStaticBuffer(sp::gpu::getDevice(), dust_positions.data(),
            static_cast<unsigned int>(dust_positions.size() * sizeof(glm::vec3)), false);
        gpu_spacedust_signs = Gpu3D::createStaticBuffer(sp::gpu::getDevice(), signs.data(),
            static_cast<unsigned int>(signs.size() * sizeof(float)), false);
    }
}

GuiViewport3D::~GuiViewport3D()
{
    SingularityRenderPass::destroyContext(singularity_context);
    singularity_context = nullptr;
}

GuiViewport3D::SceneAtmosphere GuiViewport3D::computeSceneAtmosphere(const glm::vec3& view_camera_position)
{
    SceneAtmosphere atmosphere;
    glm::vec2 camera_pos2{view_camera_position.x, view_camera_position.y};

    for (auto [entity, nr, t] : sp::ecs::Query<NebulaRenderer, sp::Transform>())
    {
        atmosphere.nebula_infos.push_back({
            t.getPosition(),
            nr.radius,
            nr.fog_transition_distance,
            nr.fog_color,
            nr.visibility_distance
        });
    }

    float default_draw_distance = PreferencesManager::get("default_draw_distance", "25000").toFloat();
    atmosphere.nebula_fog_factor = 0.0f;
    atmosphere.nebula_fog_color = glm::vec3{0.0f};
    atmosphere.in_nebula_visibility_distance = default_draw_distance;
    atmosphere.effective_fog_distance = 0.0f;

    if (PreferencesManager::get("nebula_fog", "1") == "1")
    {
        for (const auto& info : atmosphere.nebula_infos)
        {
            const float dist = glm::length(info.position - camera_pos2);
            const float fade_zone = info.fog_transition_distance > 0.0f
                ? info.fog_transition_distance
                : 1000.0f;
            const float fog_radius = info.radius * 0.8f;
            const float transition_start = fog_radius + 1.0f * fade_zone;
            const float transition_end = fog_radius - 0.8f * fade_zone;
            const float transition_range = transition_start - transition_end;

            if (dist <= transition_start)
            {
                const float influence = std::clamp((transition_start - dist) / transition_range, 0.0f, 1.0f);
                if (influence > atmosphere.nebula_fog_factor)
                {
                    atmosphere.nebula_fog_factor = influence;
                    atmosphere.nebula_fog_color = info.fog_color;
                    atmosphere.in_nebula_visibility_distance = std::max(0.0f, info.visibility_distance);
                }
            }
        }
        if (atmosphere.nebula_fog_factor > 0.0f)
            atmosphere.effective_fog_distance = glm::mix(default_draw_distance,
                atmosphere.in_nebula_visibility_distance, atmosphere.nebula_fog_factor);
    }
    atmosphere.far_plane = far_plane_override > 0.0f
        ? far_plane_override
        : glm::mix(default_draw_distance, atmosphere.in_nebula_visibility_distance,
            atmosphere.nebula_fog_factor);
    return atmosphere;
}

void GuiViewport3D::renderSceneContents(const SceneAtmosphere& atmosphere,
    const glm::vec3& render_camera_position, const glm::mat4& render_view_matrix,
    const glm::mat4& render_projection_matrix, const glm::mat4& render_clip_projection_matrix,
    float camera_fov, ProjectionType render_projection_type,
    float ortho_height, float ortho_width, float far_plane,
    bool ignore_nebula_occlusion, const glm::vec2& viewport_pixel_size,
    bool allow_engine_particles, bool draw_spacedust,
    const glm::vec4* view_space_clip_plane)
{
    const glm::vec3 saved_camera_position = camera_position;
    const glm::mat4 saved_view_matrix = view_matrix;
    const glm::mat4 saved_projection_matrix = projection_matrix;
    camera_position = render_camera_position;
    view_matrix = render_view_matrix;
    projection_matrix = render_projection_matrix;
    // Systems queried by RenderSystem still read the legacy global camera.
    // Point them at this viewport for the duration of this scene render.
    ::camera_position = render_camera_position;
    ::camera_yaw = camera_yaw;
    ::camera_pitch = camera_pitch;
    ::camera_roll = camera_roll;
    const float render_aspect = viewport_pixel_size.x / std::max(viewport_pixel_size.y, 1.0f);

    // Draw starbox.
    SingularityRenderPass::setBackgroundSkybox(nullptr, nullptr, 0.0f);
    if (starbox_enabled)
    {
        string skybox_name = "skybox/default";
        if (gameGlobalInfo)
            skybox_name = "skybox/" + gameGlobalInfo->default_skybox;

        string local_skybox_name = skybox_name;
        float local_skybox_factor = 0.0f;
        float best_skybox_depth = 0.0f;

        // Check Zone-based skybox transitions (polygon zones)
        for (auto [entity, zone, t] : sp::ecs::Query<Zone, sp::Transform>())
        {
            if (zone.skybox.empty()) continue;

            auto pos = t.getPosition() - glm::vec2(camera_position.x, camera_position.y);
            float factor = 0.0f;
            if (insidePolygon(zone.outline, pos))
            {
                factor = zone.skybox_fade_distance <= 0.0f
                    ? 1.0f
                    : std::clamp(distanceToEdge(zone.outline, pos) / zone.skybox_fade_distance, 0.0f, 1.0f);
            }

            if (factor > best_skybox_depth)
            {
                best_skybox_depth = factor;
                local_skybox_name = "skybox/" + zone.skybox;
                local_skybox_factor = factor;
            }
        }

        auto getCubemap = [&](const string& name) -> SDL_GPUTexture* {
            auto& cubemap = skybox_gpu_textures[name];
            if (!cubemap)
                cubemap = std::make_unique<Gpu3D::GpuCubemap>(name.c_str());
            return cubemap->get();
        };
        SDL_GPUTexture* global_cubemap = getCubemap(skybox_name);
        SDL_GPUTexture* local_cubemap = getCubemap(local_skybox_name);
        SDL_GPUDevice* device = sp::gpu::getDevice();
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("starbox");
        // The starbox is a cube viewed from the inside. Culling makes it
        // disappear when the projection's Y flip reverses screen-space
        // winding (WebGPU), so draw both faces; the depth buffer still keeps
        // the scene in front.
        SDL_GPUGraphicsPipeline* pipeline = (device && pass && stages) ? Gpu3D::getPipeline(device,
            stages, &Gpu3D::positionLayout(), Gpu3D::Blend::Opaque,
            Gpu3D::DepthWrite::Off, Gpu3D::DepthTest::On, Gpu3D::Cull::None,
            Gpu3D::Topology::Triangles) : nullptr;
        float skybox_scale = 100.0f;
        if (render_projection_type == ProjectionType::Orthographic)
        {
            skybox_scale = orthographic_view_height > 0.0f
                ? std::max(ortho_width, ortho_height)
                : std::max(100.0f, camera_position.z * 2.0f);
        }
        if (pipeline && global_cubemap && local_cubemap && gpu_starbox_vertex && gpu_starbox_index)
        {
            glm::mat4 skybox_view = glm::mat4(glm::mat3(view_matrix));
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            Gpu3D::pushStarbox(commands, render_clip_projection_matrix, skybox_view, skybox_scale, local_skybox_factor);
            SDL_GPUTexture* skyboxes[] = {global_cubemap, local_cubemap};
            Gpu3D::bindSamplers(pass, skyboxes, sp::gpu::linearClampSampler(device), 2);
            SDL_GPUBuffer* vbos[] = {gpu_starbox_vertex};
            Gpu3D::bindBuffersAndDraw(pass, vbos, 1, gpu_starbox_index, 36, 0);
            SingularityRenderPass::setBackgroundSkybox(
                global_cubemap, local_cubemap, local_skybox_factor);
        }
        if (gameGlobalInfo)
        {
            DecalRenderer::renderBackgroundSkyboxLayers(
                render_clip_projection_matrix,
                view_matrix,
                skybox_scale,
                gameGlobalInfo->background_skybox_layers
            );
        }
    }

    if (allow_engine_particles)
    {
    // Emit engine particles.
    const bool use_engine_thruster_effect = EngineThrusterEffect::isActive();
    for (auto [entity, mrc, ee, transform, impulse] : sp::ecs::Query<MeshRenderComponent, EngineEmitter, sp::Transform, ImpulseEngine>())
    {
        // Don't bother if using the shader-based cone effect.
        if (use_engine_thruster_effect) continue;

        // Don't bother if the impulse engines aren't engaged.
        if (impulse.actual != 0.0f)
        {
            // Don't bother if a particle was recently spawned.
            if (engine->getElapsedTime() - ee.last_engine_particle_time > 0.1f)
            {
                // Skip if ship is occluded by a nebula
                if (!ignore_nebula_occlusion
                    && !entity.hasComponent<NeverRadarBlocked>()
                    && !entity.hasComponent<RadarBlock>()
                    && RenderSystem::isOccludedByNebula(glm::vec2(camera_position.x, camera_position.y), transform.getPosition())
                ) {
                    ee.last_engine_particle_time = engine->getElapsedTime();
                    continue;
                }

                // Emit particles for each emitter, factoring in impulse engine
                // system state.
                for (size_t i = 0; i < ee.emitters.size(); i++)
                {
                    const auto& ed = ee.emitters[i];
                    const float time = engine->getElapsedTime();
                    const float phase_offset = static_cast<float>(entity.getIndex()) * 1.771f + static_cast<float>(i) * 0.371f;

                    // Calculate impulse engine state effects on particles.
                    const EngineThrusterScale thruster_scale = calculateEngineThrusterScale(impulse, ed.scale, time, phase_offset);

                    // Don't bother if the emitter has a near-0 radius.
                    if (thruster_scale.radius <= 0.001f) continue;

                    // Calculate emitter positions, including banking.
                    float bank_angle = 0.0f;
                    if (auto* animation = entity.getComponent<MeshRenderAnimation>())
                        bank_angle = animation->bank_angle;
                    const glm::vec3 pos3d = calculateEngineEmitterPosition(transform, bank_angle, ed);
                    // Apply emitter color and alpha modifications.
                    const glm::vec3 color = ed.color * (thruster_scale.color_intensity * thruster_scale.opacity);

                    // Render the particle.
                    ParticleEngine::spawn(
                        pos3d,
                        pos3d,
                        color,
                        color,
                        thruster_scale.radius * 2.0f,
                        0.0f,
                        thruster_scale.particle_lifetime,
                        true
                    );
                }

                // Cache time of last rendered particle.
                ee.last_engine_particle_time = engine->getElapsedTime();
            }
        }
    }

    }

    // Collect dynamic lights for nebula cloud illumination.
    DynamicLightManager::clear();

    if (DynamicLightManager::isEnabled())
    {
        // From weapon beam effects (multiple lights along the beam path).
        for (auto [entity, be, transform] : sp::ecs::Query<BeamEffect, sp::Transform>())
        {
            if (be.lifetime <= 0.0f) continue;

            glm::vec3 start_point(transform.getPosition().x, transform.getPosition().y, be.source_offset.z);
            glm::vec3 end_point(be.target_location.x, be.target_location.y, be.target_offset.z);
            float beam_length = glm::length(end_point - start_point);
            glm::vec3 color = glm::vec3(be.beam_color.r, be.beam_color.g, be.beam_color.b) / 255.0f;
            float intensity = std::min(be.lifetime * 2.0f, 1.0f);
            int num_lights = std::max(1, static_cast<int>(beam_length / 800.0f));

            for (int i = 0; i <= num_lights; i++)
            {
                DynamicLightManager::add({
                    glm::mix(
                        start_point,
                        end_point,
                        static_cast<float>(i) / static_cast<float>(num_lights)
                    ),
                    color,
                    250.0f,
                    intensity
                });
            }
        }

        // From utility beam effects.
        for (auto [entity, ube, transform] : sp::ecs::Query<UtilityBeamEffect, sp::Transform>())
        {
            if (ube.lifetime <= 0.0f) continue;

            glm::vec3 start_point(transform.getPosition().x, transform.getPosition().y, ube.source_offset.z);
            glm::vec3 end_point(ube.target_location.x, ube.target_location.y, ube.target_offset.z);
            float beam_length = glm::length(end_point - start_point);
            // TODO: UtilityBeamEFfect color
            float intensity = std::min(ube.lifetime * 2.0f, 1.0f);
            int num_lights = std::max(1, static_cast<int>(beam_length / 800.0f));

            for (int i = 0; i <= num_lights; i++)
            {
                DynamicLightManager::add({
                    glm::mix(
                        start_point,
                        end_point,
                        static_cast<float>(i) / static_cast<float>(num_lights)
                    ),
                    glm::vec3(0.6f, 0.4f, 0.8f),
                    250.0f,
                    intensity
                });
            }
        }

        // From explosions (center of the sphere, radius scales with visual size).
        for (auto [entity, ee, transform] : sp::ecs::Query<ExplosionEffect, sp::Transform>())
        {
            const float progress = ee.lifetime / ee.max_lifetime;
            if (progress <= 0.0f) continue;

            float f = 1.0f - progress;
            float explosion_scale;

            if (f < 0.2f) explosion_scale = f * 5.0f;
            else if (ee.electrical)
                explosion_scale = Tween<float>::easeOutQuad(f, 0.2f, 1.0f, 0.8f, 1.0f);
            else
                explosion_scale = Tween<float>::easeOutQuad(f, 0.2f, 1.0f, 1.0f, 1.3f);

            glm::vec3 color;
            if (ee.electrical)
            {
                color = random(0, 1) > 0.5f
                    ? glm::vec3(0.3f, 0.5f, 1.0f)
                    : glm::vec3(1.0f, 1.0f, 1.0f);
            }
            else color = glm::vec3(1.0f, 0.5f, 0.15f);

            DynamicLightManager::add({
                glm::vec3(transform.getPosition(), 0.0f),
                color,
                explosion_scale * ee.size * 2.0f,
                std::min((1.0f - progress) * 2.0f, 1.0f)
            });
        }

        // From engine emitters (one light per emitter, radius = emitter span * 2).
        for (auto [entity, mrc, ee, transform, impulse] : sp::ecs::Query<MeshRenderComponent, EngineEmitter, sp::Transform, ImpulseEngine>())
        {
            if (impulse.actual == 0.0f) continue;

            // Find the span of emitter positions in local space.
            float min_x = std::numeric_limits<float>::max();
            float max_x = std::numeric_limits<float>::lowest();

            for (auto& ed : ee.emitters)
            {
                float ex = ed.position.x;
                if (ex < min_x) min_x = ex;
                if (ex > max_x) max_x = ex;
            }

            float emitter_span = max_x - min_x;
            float light_radius = std::max(emitter_span * 2.0f, 500.0f);

            float bank_angle = 0.0f;
            if (auto* animation = entity.getComponent<MeshRenderAnimation>())
                bank_angle = animation->bank_angle;
            for (auto ed : ee.emitters)
            {
                DynamicLightManager::add({
                    calculateEngineEmitterPosition(transform, bank_angle, ed),
                    ed.color,
                    light_radius,
                    std::abs(impulse.actual)
                });
            }
        }

        // From shield hits (at ship position when hit_effect > 0).
        for (auto [entity, shields, transform] : sp::ecs::Query<Shields, sp::Transform>())
        {
            float max_hit = 0.0f;
            for (auto& shield : shields.entries)
                max_hit = std::max(max_hit, shield.hit_effect);
            if (max_hit <= 0.0f) continue;

            float ship_radius = 1000.0f;
            if (auto physics = entity.getComponent<sp::Physics>())
                ship_radius = std::max(physics->getSize().x, physics->getSize().y);

            DynamicLightManager::add({
                glm::vec3(transform.getPosition(), 0.0f),
                glm::vec3(0.5f, 0.7f, 1.0f),
                ship_radius * 3.0f,
                std::min(max_hit * 2.0f, 1.0f)
            });
        }
    }

    // Apply pre-computed nebula fog.
    if (fog_enabled && PreferencesManager::get("nebula_fog", "1") == "1")
        // Ramp fog strength with the same influence factor so distant
        // objects dim gradually on entry, instead of jumping when the fog
        // curve first enables at the full draw distance.
        ShaderRegistry::setFog(atmosphere.nebula_fog_color, atmosphere.effective_fog_distance, atmosphere.nebula_fog_factor);
    else ShaderRegistry::setFog(glm::vec3{0.0f}, 0.0f);

    // Update view matrix in shaders.
    ShaderRegistry::updateProjectionView({}, view_matrix, engine->getElapsedTime());

    const bool previous_depth_clip = Gpu3D::isDepthClipEnabled();
    if (view_space_clip_plane)
        Gpu3D::setDepthClipEnabled(true);
    RenderSystem::post_opaque_render = [this]() {
        if (!SingularityRenderPass::isPassActive())
            ParticleEngine::render(ShaderRegistry::getActiveProjection(), this->view_matrix);
    };
    glm::mat4 scene_projection;
    float scene_far_plane = far_plane;
    bool oblique_clip_applied = false;
    RenderSystem render_system;
    render_system.render3D(render_aspect, camera_fov, render_projection_type, far_plane,
        ortho_height, ignore_nebula_occlusion, viewport_pixel_size,
        view_space_clip_plane, &scene_projection, &scene_far_plane, &oblique_clip_applied);
    RenderSystem::post_opaque_render = nullptr;
    const glm::mat4 scene_clip_projection = ShaderRegistry::getActiveProjection();
    if (SingularityRenderPass::isPassActive())
        SingularityRenderPass::setPassDepthInfo(scene_far_plane,
            glm::inverse(scene_clip_projection), oblique_clip_applied);

    bool spacedust_drawn = false;
    auto renderSpacedust = [&]()
    {
        if (!(draw_spacedust && show_spacedust && my_spaceship)) return;
        // Derive the streak length from how far and how much the camera turned
        // over a fake fixed exposure.
        const float now = engine->getElapsedTime();
        const glm::mat4 dust_rotation = glm::mat4(glm::mat3(view_matrix));
        glm::vec3 camera_delta{0.0f};
        glm::mat4 previous_rotation = dust_rotation;

        if (spacedust_camera_history_valid)
        {
            const glm::vec3 camera_movement = camera_position - spacedust_last_camera_position;
            const bool camera_teleported = glm::length2(camera_movement) >= SPACEDUST_MAX_CAMERA_JUMP * SPACEDUST_MAX_CAMERA_JUMP;
            const bool camera_snapped = viewRotationAngle(spacedust_last_rotation, dust_rotation) >= SPACEDUST_MAX_ROTATION_JUMP;

            // Cap delta if the camera suddenly moved, or else we'll have weird
            // behavior.
            if (!camera_teleported && !camera_snapped)
            {
                const float delta_time = std::max(now - spacedust_last_camera_time, 1.0f / 240.0f);
                camera_delta = camera_movement * (SPACEDUST_EXPOSURE / delta_time);
                previous_rotation = spacedust_last_rotation;
            }
        }

        spacedust_last_camera_position = camera_position;
        spacedust_last_camera_time = now;
        spacedust_last_rotation = dust_rotation;
        spacedust_camera_history_valid = true;

        const glm::vec3 camera_mod = wrapCameraPosition(camera_position);

        SDL_GPUDevice* device = sp::gpu::getDevice();
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("spacedust");
        SDL_GPUGraphicsPipeline* pipeline = (device && pass && stages) ? Gpu3D::getPipeline(device,
            stages, &Gpu3D::spacedustLayout(), Gpu3D::Blend::Additive, Gpu3D::DepthWrite::Off,
            Gpu3D::DepthTest::On, Gpu3D::Cull::None, Gpu3D::Topology::Lines) : nullptr;
        if (pipeline && gpu_spacedust_buffer && gpu_spacedust_signs)
        {
            Gpu3D::pushSpacedust(commands, scene_clip_projection, dust_rotation, previous_rotation,
                camera_mod, SPACEDUST_BOX_SIZE, camera_delta,
                glm::vec2(2.0f / std::max(viewport_pixel_size.x, 1.0f),
                    2.0f / std::max(viewport_pixel_size.y, 1.0f)),
                SPACEDUST_MIN_STREAK_PIXELS, SPACEDUST_MAX_STREAK_PIXELS,
                glm::vec2(SPACEDUST_NEAR_FADE_START, SPACEDUST_NEAR_FADE_END),
                glm::vec2(SPACEDUST_FAR_FADE_START, SPACEDUST_FAR_FADE_END));
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            SDL_GPUBuffer* vbos[] = {gpu_spacedust_buffer, gpu_spacedust_signs};
            Gpu3D::bindBuffersAndDraw(pass, vbos, 2, nullptr, 0,
                static_cast<unsigned int>(2 * spacedust_particle_count));
        }

        Gpu3D::setPassState(Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off);
        spacedust_drawn = true;
    };

    // Render transparent thruster/particle/spacedust overlays into a separate
    // target so the singularity shader can composite them over the lensed scene.
    if (SingularityRenderPass::isPassActive() && SingularityRenderPass::beginOverlayPass())
    {
        Gpu3D::setOverlayPassEnabled(true);
        ParticleEngine::render(scene_clip_projection, view_matrix);
        renderEngineThrusterOverlay();
        renderSpacedust();
        RenderSystem::renderNebulaOverlay();
        Gpu3D::setOverlayPassEnabled(false);
        SingularityRenderPass::endOverlayPass();
    }

    if (!spacedust_drawn)
        renderSpacedust();

    Gpu3D::setDepthClipEnabled(previous_depth_clip);
    camera_position = saved_camera_position;
    view_matrix = saved_view_matrix;
    projection_matrix = saved_projection_matrix;
    // Leave the globals pointing at the last rendered camera; renderers and
    // particle systems outside the pass consume them after this function.
    ::camera_position = render_camera_position;
}

std::vector<SingularityRenderPass::VisibleSingularity> GuiViewport3D::prepareSingularityView(
    sp::RenderTarget& renderer, const SingularityRenderPass::ViewInfo& view_info,
    const glm::mat4& view_matrix, float camera_fov, ProjectionType projection_type,
    float ortho_height, float ortho_width, bool ignore_nebula_occlusion,
    int view_depth, PortalClipPlane parent_clip_plane)
{
    auto visible = SingularityRenderPass::collectVisible(view_info);
    if (parent_clip_plane.active)
    {
        visible.erase(std::remove_if(visible.begin(), visible.end(),
            [&](const SingularityRenderPass::VisibleSingularity& singularity)
            {
                return glm::dot(singularity.position - parent_clip_plane.point,
                    parent_clip_plane.normal) < 0.0f;
            }), visible.end());
    }
    const int child_depth = view_depth + 1;
    if (child_depth > static_cast<int>(SingularityRenderPass::MAX_PORTAL_RECURSION))
        return visible;

    static constexpr int MAX_VIEWS = static_cast<int>(SingularityRenderPass::MAX_PORTAL_VIEWS);
    auto& context = *singularity_context;
    auto makeKey = [&](const SingularityRenderPass::VisibleSingularity& singularity)
    {
        PortalCacheKey key;
        key.camera_position = view_info.camera_position;
        key.camera_right = view_info.camera_right;
        key.camera_up = view_info.camera_up;
        key.camera_forward = view_info.camera_forward;
        key.tan_half_fov = view_info.tan_half_fov;
        key.aspect = view_info.aspect;
        key.near_plane = view_info.near_plane;
        key.viewport_size = view_info.viewport_size;
        key.target_position = singularity.target_position;
        key.radius = singularity.radius;
        return key;
    };

    bool refresh_slot[SingularityRenderPass::MAX_PORTAL_VIEWS] = {};
    if (view_depth == 0)
    {
        portal_cache_frame++;
        bool used[SingularityRenderPass::MAX_PORTAL_VIEWS] = {};
        for (auto& singularity : visible)
        {
            singularity.portal_slot = -1;
            if (!(singularity.type == 1 && singularity.has_target && singularity.portal_visible))
                continue;
            int slot = -1;
            for (int n = 0; n < MAX_VIEWS; n++)
            {
                if (used[n]) continue;
                if (portal_slots[n].entity == singularity.entity)
                {
                    slot = n;
                    break;
                }
            }
            if (slot < 0)
            {
                for (int n = 0; n < MAX_VIEWS; n++)
                {
                    if (used[n]) continue;
                    if (!portal_slots[n].has_image)
                    {
                        slot = n;
                        break;
                    }
                }
                if (slot < 0)
                {
                    for (int n = 0; n < MAX_VIEWS; n++)
                    {
                        if (used[n]) continue;
                        slot = n;
                        break;
                    }
                }
                if (slot >= 0)
                {
                    portal_slots[slot] = {};
                    portal_slots[slot].entity = singularity.entity;
                    SingularityRenderPass::resetPortalView(context, 1, slot);
                }
            }
            if (slot >= 0)
            {
                used[slot] = true;
                singularity.portal_slot = slot;
            }
        }
        for (auto& singularity : visible)
        {
            if (singularity.portal_slot < 0 || singularity.type != 1) continue;
            auto& slot = portal_slots[singularity.portal_slot];
            const PortalCacheKey key = makeKey(singularity);
            if (!slot.key_valid || !(slot.key == key)
                || !SingularityRenderPass::isPortalReady(context, 1, singularity.portal_slot))
            {
                slot.key = key;
                slot.key_valid = true;
                slot.has_image = false;
                slot.last_refresh = 0;
                SingularityRenderPass::resetPortalView(context, 1, singularity.portal_slot);
            }
        }
        for (int n = 0; n < MAX_VIEWS; n++)
        {
            if (!used[n])
            {
                portal_slots[n] = {};
                SingularityRenderPass::resetPortalView(context, 1, n);
            }
        }
        int active_count = 0;
        int refresh_count = 0;
        for (int n = 0; n < MAX_VIEWS; n++)
        {
            if (!used[n]) continue;
            active_count++;
            if (!portal_slots[n].has_image)
            {
                refresh_slot[n] = true;
                refresh_count++;
            }
        }
        int budget = std::max(1, (active_count + 1) / 2);
        budget = std::max(0, budget - refresh_count);
        while (budget > 0)
        {
            int oldest = -1;
            for (int n = 0; n < MAX_VIEWS; n++)
            {
                if (!used[n] || refresh_slot[n]) continue;
                if (oldest < 0 || portal_slots[n].last_refresh < portal_slots[oldest].last_refresh)
                    oldest = n;
            }
            if (oldest < 0) break;
            refresh_slot[oldest] = true;
            budget--;
        }
    }
    else
    {
        SingularityRenderPass::resetPortalViews(context, child_depth);
        int portal_slot_count = 0;
        for (auto& singularity : visible)
        {
            singularity.portal_slot = -1;
            if (singularity.type == 1 && singularity.has_target && singularity.portal_visible
                && portal_slot_count < static_cast<int>(SingularityRenderPass::MAX_PORTAL_VIEWS))
                singularity.portal_slot = portal_slot_count++;
        }
    }

    for (const auto& singularity : visible)
    {
        if (singularity.portal_slot < 0)
            continue;
        if (view_depth == 0 && !refresh_slot[singularity.portal_slot])
        {
            auto& slot = portal_slots[singularity.portal_slot];
            if (slot.has_image && SingularityRenderPass::isPortalReady(context, 1, singularity.portal_slot))
                SingularityRenderPass::markPortalUsed(context, 1, singularity.portal_slot);
            continue;
        }
        bool rendered = false;
        if (view_depth == 0)
            SingularityRenderPass::resetPortalView(context, 1, singularity.portal_slot);
        const glm::vec2 delta = singularity.target_position
            - glm::vec2(singularity.position.x, singularity.position.y);
        const glm::vec3 portal_camera_position = view_info.camera_position
            + glm::vec3(delta, 0.0f);
        const glm::mat4 portal_view_matrix = glm::translate(view_matrix, -glm::vec3(delta, 0.0f));
        const SceneAtmosphere portal_atmosphere = computeSceneAtmosphere(portal_camera_position);
        const float portal_far_plane = portal_atmosphere.far_plane;

        PortalClipPlane portal_clip_plane;
        glm::vec4 view_space_clip_plane{0.0f};
        {
            // Destination portal plane: through the target point, facing the
            // portal camera (camera-to-destination, including height tilt).
            const glm::vec3 point_world(singularity.target_position.x,
                singularity.target_position.y, singularity.position.z);
            glm::vec3 normal_world = point_world - portal_camera_position;
            if (glm::length2(normal_world) > 1e-4f)
                normal_world = glm::normalize(normal_world);
            else
            {
                glm::vec2 forward2(view_info.camera_forward.x, view_info.camera_forward.y);
                if (glm::length2(forward2) <= 1e-4f)
                    forward2 = glm::vec2(view_info.camera_right.x, view_info.camera_right.y);
                if (glm::length2(forward2) <= 1e-4f)
                    forward2 = glm::vec2(1.0f, 0.0f);
                normal_world = glm::vec3(glm::normalize(forward2), 0.0f);
            }
            const glm::vec3 point_view = glm::vec3(
                portal_view_matrix * glm::vec4(point_world, 1.0f));
            const glm::vec3 normal_view = glm::normalize(
                glm::mat3(portal_view_matrix) * normal_world);
            const float plane_d = -glm::dot(normal_view, point_view);
            const glm::vec4 candidate(normal_view, plane_d);
            if (plane_d < -1e-3f)
            {
                view_space_clip_plane = candidate;
                portal_clip_plane.point = point_world;
                portal_clip_plane.normal = normal_world;
                portal_clip_plane.active = true;
            }
        }
        const glm::vec4* clip_plane_ptr =
            portal_clip_plane.active ? &view_space_clip_plane : nullptr;

        // Main portal faces use half resolution to preserve visual detail;
        // recursive portal targets are smaller and can use quarter resolution
        // relative to their parent view.
        const int portal_divisor = child_depth <= 1 ? 2 : 4;
        const glm::ivec2 portal_extent(
            std::max(1, view_info.viewport_size.x / portal_divisor),
            std::max(1, view_info.viewport_size.y / portal_divisor));
        SingularityRenderPass::ViewInfo portal_view = view_info;
        portal_view.camera_position = portal_camera_position;
        portal_view.far_plane = portal_far_plane;
        portal_view.viewport_origin = {0, 0};
        portal_view.viewport_size = portal_extent;
        portal_view.aspect = static_cast<float>(portal_extent.x)
            / std::max(static_cast<float>(portal_extent.y), 1.0f);
        portal_view.oblique_clipped = false;
        portal_view.inverse_clip_projection = glm::mat4(1.0f);
        const glm::mat4 portal_projection_matrix = glm::perspective(glm::radians(camera_fov),
            portal_view.aspect, view_info.near_plane, portal_far_plane);
        const glm::mat4 portal_clip_projection_matrix =
            ShaderRegistry::toClipSpaceProjection(portal_projection_matrix);
        const glm::vec2 portal_pixel_size(portal_extent);

        if (child_depth < static_cast<int>(SingularityRenderPass::MAX_PORTAL_RECURSION))
        {
            auto nested_visible = prepareSingularityView(renderer, portal_view,
                portal_view_matrix, camera_fov, projection_type, ortho_height, ortho_width,
                ignore_nebula_occlusion, child_depth, portal_clip_plane);
            if (!nested_visible.empty()
                && SingularityRenderPass::beginPass(context, renderer, nested_visible, portal_view,
                    child_depth, singularity.portal_slot))
            {
                renderSceneContents(portal_atmosphere, portal_camera_position,
                    portal_view_matrix, portal_projection_matrix, portal_clip_projection_matrix,
                    camera_fov, projection_type, ortho_height, ortho_width, portal_far_plane,
                    ignore_nebula_occlusion, portal_pixel_size, false, false, clip_plane_ptr);
                if (SingularityRenderPass::finishPass())
                {
                    rendered = true;
                    if (view_depth == 0)
                    {
                        portal_slots[singularity.portal_slot].has_image = true;
                        portal_slots[singularity.portal_slot].last_refresh = portal_cache_frame;
                    }
                    continue;
                }
            }
        }

        if (SingularityRenderPass::beginPortalView(context, renderer, child_depth,
                singularity.portal_slot, portal_view))
        {
            renderSceneContents(portal_atmosphere, portal_camera_position,
                portal_view_matrix, portal_projection_matrix, portal_clip_projection_matrix,
                camera_fov, projection_type, ortho_height, ortho_width, portal_far_plane,
                ignore_nebula_occlusion, portal_pixel_size, false, false, clip_plane_ptr);
            SingularityRenderPass::endPortalView(child_depth, singularity.portal_slot);
            rendered = true;
        }
        if (view_depth == 0)
        {
            portal_slots[singularity.portal_slot].has_image = rendered;
            portal_slots[singularity.portal_slot].last_refresh = rendered ? portal_cache_frame : 0;
        }
    }

    return visible;
}

void GuiViewport3D::onDraw(sp::RenderTarget& renderer)
{
    // The GUI ticks before Updatables.
    // When the 3D screen is on the side of a station,
    // and the window is resized in a way that will hide the main screen,
    // this leaves a *one frame* gap where the 3D gui element is 'visible' but
    // will try to render with a computed empty rect.
    // Since some render paths don't support an empty viewport, just ignore the
    // draw.
    if (rect.size.x <= 0.0f || rect.size.y <= 0.0f)
    {
        SingularityRenderPass::releaseContextResources(*singularity_context);
        return;
    }

    renderer.finish();

    if (auto transform = my_spaceship.getComponent<sp::Transform>())
        soundManager->setListenerPosition(transform->getPosition(), transform->getRotation());
    else
        soundManager->setListenerPosition(glm::vec2(camera_position.x, camera_position.y), camera_yaw);

    float camera_fov = std::clamp(base_fov + fov_modifier, 30.0f, 140.0f);

    const glm::ivec2 viewport_pixel_origin = renderer.virtualToPixelPosition(rect.position);
    const glm::ivec2 viewport_pixel_end = renderer.virtualToPixelPosition(rect.position + rect.size);
    const glm::ivec2 viewport_pixel_extent = viewport_pixel_end - viewport_pixel_origin;
    if (viewport_pixel_extent.x <= 0 || viewport_pixel_extent.y <= 0)
    {
        SingularityRenderPass::releaseContextResources(*singularity_context);
        return;
    }
    const glm::vec2 viewport_pixel_size(viewport_pixel_extent);
    if (last_viewport_pixel_size != viewport_pixel_extent)
    {
        for (auto& slot : portal_slots) slot = {};
        last_viewport_pixel_size = viewport_pixel_extent;
    }
    SingularityRenderPass::beginViewportFrame(*singularity_context, viewport_pixel_extent);

    SceneAtmosphere atmosphere = computeSceneAtmosphere(camera_position);
    float far_plane = atmosphere.far_plane;

    // Calculate orthographic bounds based on camera height and FoV, unless an
    // explicit half-height was supplied by the caller.
    float ortho_height = 0.0f;
    float ortho_width = 0.0f;
    if (projection_type == ProjectionType::Orthographic)
    {
        ortho_height = orthographic_view_height > 0.0f
            ? orthographic_view_height
            : std::max(100.0f, camera_position.z) * glm::tan(glm::radians(camera_fov * 0.5f));
        ortho_width = ortho_height * (rect.size.x / rect.size.y);
        projection_matrix = glm::ortho(-ortho_width, ortho_width, -ortho_height, ortho_height, 1.0f, far_plane);
    }
    else
        projection_matrix = glm::perspective(glm::radians(camera_fov), rect.size.x / rect.size.y, RenderSystem::near_plane, far_plane);

    // Direct GPU draws bypass updateProjectionView(), so convert the
    // projection to the backend's clip-space convention.
    const glm::mat4 clip_projection_matrix = ShaderRegistry::toClipSpaceProjection(projection_matrix);

    // Camera coordinates: X across (left-to-right), Y up, Z towards.
    view_matrix = glm::rotate(glm::identity<glm::mat4>(), glm::radians(90.0f), {1.0f, 0.0f, 0.0f}); // -> X across (l-t-r), Y "towards", Z down
    view_matrix = glm::scale(view_matrix, {1.0f, 1.0f, -1.0f});  // -> X across (l-t-r), Y "towards", Z up
    view_matrix = glm::rotate(view_matrix, glm::radians(-camera_roll), {0.0f, 1.0f, 0.0f}); // Roll first, around Y (forward)
    view_matrix = glm::rotate(view_matrix, glm::radians(-camera_pitch), {1.0f, 0.0f, 0.0f}); // Then pitch around X
    view_matrix = glm::rotate(view_matrix, glm::radians(-(camera_yaw + 90.f)), {0.0f, 0.0f, 1.0f}); // Finally yaw around Z

    // Translate camera
    view_matrix = glm::translate(view_matrix, -camera_position);

    // Singularity shader offscreen render setup.
    // TODO: Iso/ortho rendering
    glm::ivec2 render_origin = viewport_pixel_origin;
    bool use_singularity_pass = false;
    if (projection_type == ProjectionType::Perspective)
    {
        // Populate view info with current/default vallues.
        SingularityRenderPass::ViewInfo view_info;
        view_info.camera_position = camera_position;
        view_info.camera_right = glm::normalize(glm::vec3(view_matrix[0][0], view_matrix[1][0], view_matrix[2][0]));
        view_info.camera_up = glm::normalize(glm::vec3(view_matrix[0][1], view_matrix[1][1], view_matrix[2][1]));
        view_info.camera_forward = glm::normalize(-glm::vec3(view_matrix[0][2], view_matrix[1][2], view_matrix[2][2]));
        view_info.tan_half_fov = glm::tan(glm::radians(camera_fov * 0.5f));
        view_info.aspect = rect.size.x / rect.size.y;
        view_info.near_plane = RenderSystem::near_plane;
        view_info.far_plane = far_plane;
        view_info.time = engine->getElapsedTime();
        view_info.viewport_origin = viewport_pixel_origin;
        view_info.viewport_size = viewport_pixel_extent;
        view_info.clear_background = clear_background;
        view_info.background_color = background_color;

        auto visible = prepareSingularityView(renderer, view_info, view_matrix,
            camera_fov, projection_type, ortho_height, ortho_width,
            ignore_nebula_occlusion, 0, PortalClipPlane{});

        if (!visible.empty()
            && SingularityRenderPass::beginPass(*singularity_context, renderer, visible, view_info))
        {
            use_singularity_pass = true;
            render_origin = {0, 0};
        }
        else
        {
            // Portal preprocessing leaves the outer target suspended.
            sp::RenderTarget::resumeGpuPass();
        }
    }

    Gpu3D::setViewportFromPixels(render_origin.x, render_origin.y,
        viewport_pixel_extent.x, viewport_pixel_extent.y);
    if (!use_singularity_pass)
    {
        if (clear_background)
        {
            sp::RenderTarget::clearGpuColorDepthRect(
                render_origin.x, render_origin.y,
                viewport_pixel_extent.x, viewport_pixel_extent.y,
                background_color
            );
        }
        else
        {
            sp::RenderTarget::clearGpuDepthRect(
                render_origin.x, render_origin.y,
                viewport_pixel_extent.x, viewport_pixel_extent.y
            );
        }
    }

    renderSceneContents(atmosphere, camera_position, view_matrix, projection_matrix,
        clip_projection_matrix, camera_fov, projection_type, ortho_height, ortho_width,
        far_plane, ignore_nebula_occlusion, viewport_pixel_size, true, true, nullptr);

    if (use_singularity_pass && !SingularityRenderPass::finishPass())
    {
        // The offscreen scene could not be composited. Render directly into
        // the restored outer target so this frame is not left blank.
        Gpu3D::setViewportFromPixels(viewport_pixel_origin.x, viewport_pixel_origin.y,
            viewport_pixel_extent.x, viewport_pixel_extent.y);
        if (clear_background)
            sp::RenderTarget::clearGpuColorDepthRect(viewport_pixel_origin.x, viewport_pixel_origin.y,
                viewport_pixel_extent.x, viewport_pixel_extent.y, background_color);
        else
            sp::RenderTarget::clearGpuDepthRect(viewport_pixel_origin.x, viewport_pixel_origin.y,
                viewport_pixel_extent.x, viewport_pixel_extent.y);
        renderSceneContents(atmosphere, camera_position, view_matrix, projection_matrix,
            clip_projection_matrix, camera_fov, projection_type, ortho_height, ortho_width,
            far_plane, ignore_nebula_occlusion, viewport_pixel_size, false, true, nullptr);
    }
    SingularityRenderPass::endViewportFrame(*singularity_context);

    auto target_comp = my_spaceship.getComponent<Target>();
    if (target_comp && target_comp->entity)
    {
        auto position = target_comp->entity.getComponent<sp::Transform>();
        float radius = 300.0f;
        if (auto physics = target_comp->entity.getComponent<sp::Physics>())
            radius = physics->getSize().x;
        SDL_GPUDevice* device = sp::gpu::getDevice();
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("billboard");
        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;
        if (device && pass && stages
            && Gpu3D::resolveTexture(device, textureManager.getTexture("redicule2.png"), gpu_texture, sampler))
        {
            Gpu3D::drawBillboard(device, stages, gpu_texture, sampler,
                glm::vec3(position ? position->getPosition() : glm::vec2(0.0f), 0.0f),
                glm::vec4(0.5f, 0.5f, 0.5f, radius * 2.5f), 0.0f, {0.0f, 0.0f},
                0.0f, Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off);
        }
    }

    // TODO: Either clean up or implement this bit of debug rendering.
    Gpu3D::setPassState(Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off);

    if (show_callsigns)
    {
        for (auto [entity, callsign, transform] : sp::ecs::Query<CallSign, sp::Transform>())
        {
            if (entity == my_spaceship) continue;

            // Skip callsigns of entities radar-obscured by nebula.
            if (!ignore_nebula_occlusion
                && !entity.hasComponent<NeverRadarBlocked>()
                && !entity.hasComponent<RadarBlock>()
                && RenderSystem::isOccludedByNebula(glm::vec2(camera_position.x, camera_position.y), transform.getPosition())
            ) continue;

            float radius = 300.0f;
            // Unlike most radius calculations, use the smaller dimension of a
            // rectangular collaider as the effective radius for callsign label
            // placement. Otherwise it'll be too high.
            if (auto physics = entity.getComponent<sp::Physics>())
                radius = std::min(physics->getSize().x, physics->getSize().y);

            glm::vec3 screen_position = worldToScreen(renderer, glm::vec3(transform.getPosition().x, transform.getPosition().y, radius));
            if (screen_position.z < 0.0f) continue;
            if (screen_position.z > 10000.0f) continue;

            const float distance_factor = 1.0f - (screen_position.z * 0.0001f);

            renderer.drawText(
                sp::Rect(screen_position.x, screen_position.y, 0, 0),
                callsign.callsign,
                sp::Alignment::Center,
                20 * distance_factor,
                bold_font,
                glm::u8vec4(255, 255, 255, static_cast<unsigned int>(128.0f * distance_factor))
            );
        }
    }

    // Render heading guides in world space.
    if (show_headings && my_spaceship)
    {
        float distance = 2500.0f;

        if (auto transform = my_spaceship.getComponent<sp::Transform>())
        {
            for (int angle = 0; angle < 360; angle += 30)
            {
                const glm::vec2 world_pos = transform->getPosition() + vec2FromAngle(angle - 90.0f) * distance;
                const glm::vec3 screen_pos = worldToScreen(renderer, glm::vec3(world_pos.x, world_pos.y, 0.0f));

                if (screen_pos.z > 0.0f)
                {
                    renderer.drawText(
                        sp::Rect(screen_pos.x, screen_pos.y, 0, 0),
                        string(angle),
                        sp::Alignment::Center,
                        30,
                        bold_font,
                        glm::u8vec4(255, 255, 255, 128)
                    );
                }
            }
        }
    }

    Gpu3D::setPassState(Gpu3D::Blend::Opaque, Gpu3D::DepthWrite::On);
    Gpu3D::setViewportFromPixels(0, 0, renderer.getPhysicalSize().x, renderer.getPhysicalSize().y);
}

glm::vec3 GuiViewport3D::worldToScreen(sp::RenderTarget& renderer, glm::vec3 world)
{
    auto view_pos = view_matrix * glm::vec4(world, 1.0f);
    auto pos = projection_matrix * view_pos;

    // Perspective division
    pos /= pos.w;

    // Window coordinates: Map x, y to range 0-1
    glm::vec3 ret;
    ret.x = pos.x * 0.5f + 0.5f;
    ret.y = pos.y * 0.5f + 0.5f;

    // Set Z to distance into the screen (negative is behind the screen).
    ret.z = -view_pos.z;

    ret.x = rect.position.x + rect.size.x * ret.x;
    ret.y = rect.position.y + rect.size.y * (1.0f - ret.y);

    return ret;
}
