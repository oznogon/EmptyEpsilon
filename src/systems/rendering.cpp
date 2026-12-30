#include "systems/rendering.h"
#include "decalRenderer.h"
#include "textureManager.h"
#include "vectorUtils.h"
#include "shaderRegistry.h"
#include "engine.h"
#include "resources.h"
#include "tween.h"
#include "random.h"
#include "dynamicLight.h"
#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include "preferenceManager.h"
#include "singularityRenderer.h"
#include "systems/sceneProjection.h"

#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/renderTarget.h>
#include <graphics/image.h>
#include <graphics/texture.h>
#include <SDL3/SDL_gpu.h>
#include <limits>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <utility>

#include "components/rendering.h"
#include "components/radarblock.h"
#include "components/zone.h"
#include "components/decals.h"
#include "components/maneuveringthrusters.h"
#include "components/impulse.h"
#include "components/beamweapon.h"
#include "components/utilityBeam.h"
#include "math/centerOfMass.h"

struct NebulaBatchEntry
{
    glm::vec3 position{0.0f};
    float size = 0.0f;
    float rotation = 0.0f; // radians
    float color_val = 0.0f;
    float alpha = 0.0f;
    float light = 0.0f;
    sp::Texture* texture = nullptr;
    int atlas_tile = -1;
    float dist2 = 0.0f; // squared distance from camera; segment split key
};

// A nebula's clouds prepared for drawing, without having drawn anything yet.
// Shell billboards occupy entries[0, shell_count), rest are clouds sorted
// far-to-near by dist2.
struct PreparedNebula
{
    bool valid = false;
    std::vector<NebulaBatchEntry> entries;
    int shell_count = 0;
    glm::vec2 proximity_fade{0.0f};
    bool use_atlas = false;
    Gpu3D::NebulaBatchBuffer* batch_buffer = nullptr;
};

struct GlobalNebulaDraw
{
    const NebulaBatchEntry* entry = nullptr;
    glm::vec2 proximity_fade{0.0f};
    sp::Texture* texture = nullptr;
    bool use_atlas = false;
};

struct OverlayNebulaEntry
{
    NebulaBatchEntry entry;
    glm::vec2 proximity_fade{0.0f};
    sp::Texture* texture = nullptr;
    bool use_atlas = false;
    float key = 0.0f;
};

static std::vector<OverlayNebulaEntry> pending_overlay_nebulae;

namespace { sp::Texture* getNebulaAtlasTexture(); }
PreparedNebula prepareNebulaGpu(sp::ecs::Entity e, sp::Transform& transform, NebulaRenderer& nr, Gpu3D::NebulaBatchBuffer& batch_buffer);
void flushNebulaSegment(const PreparedNebula& prepared, size_t begin, size_t end);
void flushGlobalNebulaDraw(const std::vector<GlobalNebulaDraw>& run, Gpu3D::NebulaBatchBuffer& batch_buffer);
void renderNebulaGpu(sp::ecs::Entity e, sp::Transform& transform, NebulaRenderer& nr, Gpu3D::NebulaBatchBuffer& batch_buffer);
void renderExplosionGpu(sp::ecs::Entity e, sp::Transform& transform, ExplosionEffect& ee);

std::vector<RenderSystem::RenderHandler> RenderSystem::render_handlers;
std::function<void()> RenderSystem::post_opaque_render;
std::vector<RenderSystem::NebulaOccluder> RenderSystem::nebula_occluder_cache;
bool RenderSystem::current_orthographic = false;
glm::vec2 RenderSystem::current_viewport_pixel_size{0.0f};
bool RenderSystem::current_ignore_nebula_occlusion = false;

void RenderSystem::refreshNebulaCache()
{
    nebula_occluder_cache.clear();
    glm::vec2 source{ camera_position.x, camera_position.y };

    for (auto [entity, radar_block, transform] : sp::ecs::Query<RadarBlock, sp::Transform>())
    {
        NebulaOccluder occ;
        occ.position = transform.getPosition();
        const float occlusion_radius = radar_block.range * 0.8f;

        if (auto zone = entity.getComponent<Zone>(); zone && zone->hasShape())
        {
            if (!pointInPolygonOrOnEdge(zone->outline, source - occ.position))
            {
                occ.use_polygon = true;
                occ.outline = zone->outline;
            }
            nebula_occluder_cache.push_back(occ);
            continue;
        }

        if (auto nr = entity.getComponent<NebulaRenderer>())
        {
            const float fade_zone = nr->fog_transition_distance > 0.0f
                ? nr->fog_transition_distance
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
    if (current_ignore_nebula_occlusion)
        return false;
    // Only obfuscate targets more than 5U (5000 units) from the camera.
    // Nearer objects always stay visible, so meshes just inside the nebula
    // edge do not pop in as the occlusion radius shrinks while entering.
    if (glm::length2(target - source) <= 5000.0f * 5000.0f)
        return false;
    for (const auto& occ : occluders)
    {
        if (occ.use_polygon)
        {
            if (segmentIntersectsPolygon(occ.outline, source - occ.position, target - occ.position))
                return true;
            continue;
        }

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

void RenderSystem::render3D(float aspect, float camera_fov, ProjectionType projection_type,
    float far_plane, float orthographic_height, bool ignore_nebula_occlusion,
    glm::vec2 viewport_pixel_size, const glm::vec4* view_space_clip_plane,
    glm::mat4* out_scene_projection, float* out_scene_far_plane,
    bool* out_oblique_clip_applied)
{
    bool oblique_clip_applied = false;
    current_orthographic = projection_type == ProjectionType::Orthographic;
    current_viewport_pixel_size = viewport_pixel_size;
    current_ignore_nebula_occlusion = ignore_nebula_occlusion;
    if (SingularityRenderPass::isPassActive())
        pending_overlay_nebulae.clear();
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
                    && !it->entity.hasComponent<SingularityRenderer>()
                    && isOccludedByNebula(glm::vec2(camera_position.x, camera_position.y),
                                          it->transform->getPosition(),
                                          nebula_occluder_cache))
                    it = render_list.erase(it);
                else ++it;
            }
        }
    }

    // Every bucket must share one far plane: depth written under one
    // bucket's projection is tested against fragments drawn under another
    // bucket's projection in later passes (e.g. a distant nebula testing
    // against a nearer opaque mesh), and mismatched far planes make those
    // depth values incomparable, letting far transparent objects render
    // over nearer opaque ones. The unified far plane preserves the maximum
    // visibility the per-bucket planes allowed.
    const float unified_far_plane = SceneProjection::effectiveFarPlane(far_plane, render_lists.size());
    glm::mat4 scene_projection;
    if (projection_type == ProjectionType::Orthographic)
    {
        // Use an explicit half-height when provided (top-down map views),
        // otherwise derive it from the camera distance and field of view.
        const float height = orthographic_height > 0.0f
            ? orthographic_height
            : std::max(100.0f, camera_position.z) * glm::tan(glm::radians(camera_fov * 0.5f));
        const float width = height * aspect;
        scene_projection = glm::ortho(-width, width, -height, height, 1.0f, unified_far_plane);
    }
    else
    {
        scene_projection = glm::perspective(glm::radians(camera_fov), aspect, near_plane, unified_far_plane);
        if (view_space_clip_plane)
            scene_projection = SceneProjection::applyObliqueClipPlane(scene_projection,
                *view_space_clip_plane, unified_far_plane, &oblique_clip_applied);
    }
    if (out_scene_projection) *out_scene_projection = scene_projection;
    if (out_scene_far_plane) *out_scene_far_plane = unified_far_plane;
    if (out_oblique_clip_applied) *out_oblique_clip_applied = oblique_clip_applied;
    ShaderRegistry::updateProjectionView(scene_projection, {});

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

    // Transparent effects pass, back to front (explosions, shields, planet
    // atmospheres). These remain behind nebulae, which attenuate them. Beams
    // and fire rings depth-sort with nebulae below.
    for (int n = static_cast<int>(render_lists.size()) - 1; n >= 0; n--)
    {
        auto& render_list = render_lists[n];

        Gpu3D::setPassState(Gpu3D::Blend::Additive, Gpu3D::DepthWrite::Off);
        for (auto info : render_list)
        {
            if (info.transparent
                && !info.entity.hasComponent<NebulaRenderer>()
                && !info.entity.hasComponent<BillboardRenderer>()
                && !info.entity.hasComponent<BeamEffect>()
                && !info.entity.hasComponent<UtilityBeamEffect>()
                // Engine thrusters render in the nebula/billboard pass, let
                // distant nebula billboards blend over nearby plumes because
                // the additive plume writes no depth.
                && !info.entity.hasComponent<EngineEmitter>())
                info.call_rif(info.rif, info.entity, *info.transform, info.component_ptr);
        }
    }

    // Split nebula clouds around thrusters in the final pass.
    struct ThrusterAnchor { sp::ecs::Entity entity; float dist2; };
    std::vector<ThrusterAnchor> thruster_anchors;

    for (auto [entity, ee, transform, mrc] : sp::ecs::Query<EngineEmitter, sp::Transform, MeshRenderComponent>())
    {
        float bank_angle = 0.0f;
        if (auto* animation = entity.getComponent<MeshRenderAnimation>())
            bank_angle = animation->bank_angle;
        float best = std::numeric_limits<float>::max();
        for (const auto& emitter : ee.emitters)
        {
            glm::vec3 pos = calculateEngineEmitterPosition(transform, bank_angle, emitter);
            best = std::min(best, glm::length2(camera_position - pos));
        }
        if (best == std::numeric_limits<float>::max())
            best = glm::length2(camera_position - glm::vec3{transform.getPosition(), 0.0f});
        thruster_anchors.push_back({entity, best});
    }

    auto anchorDist2 = [&](sp::ecs::Entity entity, const sp::Transform& transform) -> float
    {
        for (const auto& anchor : thruster_anchors)
            if (anchor.entity == entity)
                return anchor.dist2;
        return glm::length2(camera_position - glm::vec3{transform.getPosition(), 0.0f});
    };

    // Nebulae, static billboards (black/wormholes), beams and engine thrusters
    // are interleaved per cloud/object by depth so overlapping effects blend in
    // a consistent back-to-front order instead of flickering or being covered
    // by clouds that are actually behind them.
    for (int n = static_cast<int>(render_lists.size()) - 1; n >= 0; n--)
    {
        auto& render_list = render_lists[n];

        Gpu3D::setPassState(Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off);

        struct FinalEvent
        {
            float key = 0.0f;
            int kind = 0; // 0 = nebula cloud, 1 = render entry
            GlobalNebulaDraw nebula;
            const RenderEntry* entry = nullptr;
        };
        std::vector<PreparedNebula> prepareds;
        prepareds.reserve(std::count_if(render_list.begin(), render_list.end(),
            [](const RenderEntry& info) { return info.transparent && info.entity.hasComponent<NebulaRenderer>(); }));
        Gpu3D::NebulaBatchBuffer* global_batch_buffer = nullptr;

        for (auto& info : render_list)
        {
            if (!info.transparent)
                continue;
            if (info.entity.hasComponent<NebulaRenderer>())
            {
                auto* rif = reinterpret_cast<Render3DInterface<NebulaRenderer, true>*>(info.rif);
                auto* nebula_system = static_cast<NebulaRenderSystem*>(rif);
                auto* nr = reinterpret_cast<NebulaRenderer*>(info.component_ptr);
                auto prepared = prepareNebulaGpu(info.entity, *info.transform, *nr, nebula_system->batch_buffer);
                if (!prepared.valid)
                    continue;
                global_batch_buffer = prepared.batch_buffer;
                prepareds.push_back(std::move(prepared));
            }
        }

        std::vector<FinalEvent> events;
        sp::Texture* atlas_texture = getNebulaAtlasTexture();
        for (auto& prepared : prepareds)
        {
            const bool use_atlas = prepared.use_atlas && atlas_texture != nullptr;
            for (size_t i = 0; i < prepared.entries.size(); i++)
            {
                const auto& entry = prepared.entries[i];
                const bool shell = static_cast<int>(i) < prepared.shell_count;
                const float key = shell ? std::numeric_limits<float>::infinity() : entry.dist2;
                if (SingularityRenderPass::isInFrontOfSingularity(entry.position))
                {
                    pending_overlay_nebulae.push_back({entry, prepared.proximity_fade,
                        use_atlas ? atlas_texture : entry.texture, use_atlas, key});
                    continue;
                }
                GlobalNebulaDraw draw;
                draw.entry = &entry;
                draw.proximity_fade = prepared.proximity_fade;
                draw.texture = use_atlas ? atlas_texture : entry.texture;
                draw.use_atlas = use_atlas;
                events.push_back({key, 0, draw, nullptr});
            }
        }
        for (auto& info : render_list)
        {
            if (!info.transparent || info.entity.hasComponent<NebulaRenderer>())
                continue;
            if (info.entity.hasComponent<BillboardRenderer>()
                && !SingularityRenderPass::isSuppressed(info.entity))
            {
                const float key = glm::length2(camera_position - glm::vec3{info.transform->getPosition(), 0.0f});
                events.push_back({key, 1, {}, &info});
            }
            else if (info.entity.hasComponent<EngineEmitter>())
            {
                events.push_back({anchorDist2(info.entity, *info.transform), 1, {}, &info});
            }
            else if (auto* be = info.entity.getComponent<BeamEffect>())
            {
                const glm::vec3 start{info.transform->getPosition(), be->source_offset.z};
                const glm::vec3 end{be->target_location, be->target_offset.z};
                const glm::vec3 diff = end - start;
                const float len2 = glm::dot(diff, diff);
                const float t = len2 > 0.0f
                    ? std::clamp(glm::dot(camera_position - start, diff) / len2, 0.0f, 1.0f)
                    : 0.0f;
                const glm::vec3 closest = start + diff * t;
                events.push_back({glm::length2(camera_position - closest), 1, {}, &info});
            }
            else if (auto* ube = info.entity.getComponent<UtilityBeamEffect>())
            {
                const glm::vec3 start{info.transform->getPosition(), ube->source_offset.z};
                const glm::vec3 end{ube->target_location, ube->target_offset.z};
                const glm::vec3 diff = end - start;
                const float len2 = glm::dot(diff, diff);
                const float t = len2 > 0.0f
                    ? std::clamp(glm::dot(camera_position - start, diff) / len2, 0.0f, 1.0f)
                    : 0.0f;
                const glm::vec3 closest = start + diff * t;
                events.push_back({glm::length2(camera_position - closest), 1, {}, &info});
            }
        }
        std::stable_sort(events.begin(), events.end(),
            [](const FinalEvent& a, const FinalEvent& b) { return a.key > b.key; });

        std::vector<GlobalNebulaDraw> nebula_run;
        auto flush_nebula_run = [&]() {
            if (!nebula_run.empty() && global_batch_buffer)
                flushGlobalNebulaDraw(nebula_run, *global_batch_buffer);
            nebula_run.clear();
        };
        for (const auto& event : events)
        {
            if (event.kind == 0)
            {
                if (!nebula_run.empty()
                    && (nebula_run.back().texture != event.nebula.texture
                        || nebula_run.back().use_atlas != event.nebula.use_atlas))
                    flush_nebula_run();
                nebula_run.push_back(event.nebula);
            }
            else
            {
                flush_nebula_run();
                event.entry->call_rif(event.entry->rif, event.entry->entity,
                    *event.entry->transform, event.entry->component_ptr);
            }
        }
        flush_nebula_run();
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

glm::vec3 calculateEngineEmitterPosition(const sp::Transform& transform, float bank_angle, const EngineEmitter::Emitter& emitter)
{
    glm::vec3 local_offset = emitter.position;

    if (bank_angle != 0.0f)
    {
        glm::mat4 bank_matrix = glm::rotate(
            glm::mat4(1.0f),
            glm::radians(-bank_angle),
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
    // Banking is a client-side visual effect; calculate it locally instead of
    // replicating animation state to clients.
    if (PreferencesManager::get("headless") != "" || PreferencesManager::get("client_only") != "") return;

    // Add banking animation state to entities that can bank.
    for (auto [entity, mrc, transform, physics, maneuvering] : sp::ecs::Query<MeshRenderComponent, sp::Transform, sp::Physics, ManeuveringThrusters>())
        entity.getOrAddComponent<MeshRenderAnimation>();

    // Update every banking animation so ships that stop rotating, or lose
    // their physics/thrusters, settle back to a level bank angle.
    for (auto [entity, animation] : sp::ecs::Query<MeshRenderAnimation>())
    {
        float target_bank_angle = 0.0f;
        if (auto* physics = entity.getComponent<sp::Physics>();
            physics && entity.hasComponent<MeshRenderComponent>() && entity.hasComponent<ManeuveringThrusters>())
            target_bank_angle = std::clamp(physics->getAngularVelocity(), -4.0f, 4.0f);

        animation.bank_angle = animation.bank_angle * 0.97f + target_bank_angle * 0.03f;
        if (target_bank_angle == 0.0f && std::abs(animation.bank_angle) < 0.01f)
            animation.bank_angle = 0.0f;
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
    float bank_angle = 0.0f;
    if (auto* animation = e.getComponent<MeshRenderAnimation>())
        bank_angle = animation->bank_angle;
    if (bank_angle != 0.0f)
    {
        model_matrix = glm::rotate(
            model_matrix,
            glm::radians(bank_angle),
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
    renderNebulaGpu(e, transform, nr, batch_buffer);
}

// Gather nebula clouds into one batched draw per nebula
// (see Gpu3D::drawNebulaBatch) instead of one draw call per cloud.
// Per-cloud math (shells, dynamic lights, proximity fade, fog) is unchanged.
// Pass fog/proximity/light as vertex attributes instead of uniforms.
namespace
{
// Stuff padded atlas of the three seeded cloud textures into one call while
// preserving back-to-front order across textures. Replicate gutter on edges or
// mip bleeds between tiles.
constexpr int kNebulaAtlasTile = 256;
constexpr int kNebulaAtlasGutter = 16;
constexpr int kNebulaAtlasStride = kNebulaAtlasTile + 2 * kNebulaAtlasGutter;
constexpr int kNebulaAtlasWidth = 3 * kNebulaAtlasStride;
constexpr int kNebulaAtlasHeight = kNebulaAtlasStride;
// TODO: Shouldn't be hardcoded
constexpr const char* kNebulaAtlasNames[3] = {"Nebula1.png", "Nebula2.png", "Nebula3.png"};

int nebulaAtlasTile(const string& texture_name)
{
    for (int t = 0; t < 3; t++)
        if (texture_name == kNebulaAtlasNames[t]) return t;

    return -1;
}

sp::Texture* getNebulaAtlasTexture()
{
    static std::unique_ptr<sp::BasicTexture> atlas;
    static bool tried = false;
    if (!tried)
    {
        tried = true;
        std::vector<sp::Image> images;
        bool ok = true;
        for (int t = 0; t < 3 && ok; t++)
        {
            auto stream = getResourceStream(kNebulaAtlasNames[t]);
            if (!stream)
            {
                ok = false;
                break;
            }
            images.emplace_back();
            if (!images.back().loadFromStream(stream) || images.back().getSize() != glm::ivec2{kNebulaAtlasTile, kNebulaAtlasTile})
                ok = false;
        }
        if (ok)
        {
            std::vector<glm::u8vec4> pixels(static_cast<size_t>(kNebulaAtlasWidth) * kNebulaAtlasHeight);
            for (int y = 0; y < kNebulaAtlasHeight; y++)
            {
                const int local_y = std::clamp(y - kNebulaAtlasGutter, 0, kNebulaAtlasTile - 1);
                for (int x = 0; x < kNebulaAtlasWidth; x++)
                {
                    const int tile = std::min(x / kNebulaAtlasStride, 2);
                    const int local_x = std::clamp(x - tile * kNebulaAtlasStride - kNebulaAtlasGutter, 0, kNebulaAtlasTile - 1);
                    pixels[static_cast<size_t>(y) * kNebulaAtlasWidth + x] =
                        images[tile].getPtr()[static_cast<size_t>(local_y) * kNebulaAtlasTile + local_x];
                }
            }
            std::vector<uint8_t> bytes(pixels.size() * sizeof(glm::u8vec4));
            std::memcpy(bytes.data(), pixels.data(), bytes.size());
            atlas = std::make_unique<sp::BasicTexture>(
                glm::uvec2{kNebulaAtlasWidth, kNebulaAtlasHeight}, bytes, true);
            atlas->setSmooth(true);
            atlas->generateMipmaps();
        }
        else
        {
            LOG(Warning, "[getNebulaAtlasTexture] Failed to build cloud texture atlas, falling back to per-texture draws");
        }
    }
    return atlas.get();
}

} // namespace

void flushGlobalNebulaDraw(const std::vector<GlobalNebulaDraw>& run, Gpu3D::NebulaBatchBuffer& batch_buffer)
{
    if (run.empty())
        return;
    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("billboardBatch");
    if (!device || !pass || !stages)
        return;

    static thread_local std::vector<Gpu3D::NebulaBatchVertex> verts;
    static thread_local std::vector<uint16_t> indices;
    static const glm::vec2 corners[4] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};
    static const uint16_t quad_indices[6] = {0, 2, 1, 0, 3, 2};
    constexpr size_t kMaxEntriesPerFlush = 8192;

    for (size_t offset = 0; offset < run.size(); offset += kMaxEntriesPerFlush)
    {
        const size_t count = std::min(run.size() - offset, kMaxEntriesPerFlush);
        const bool use_atlas = run[offset].use_atlas;
        sp::Texture* texture = run[offset].texture;
        if (!texture)
            continue;
        verts.clear();
        indices.clear();
        verts.reserve(count * 4);
        indices.reserve(count * 6);
        for (size_t n = 0; n < count; n++)
        {
            const auto& draw = run[offset + n];
            if (draw.texture != texture || draw.use_atlas != use_atlas)
                break;
            const auto& entry = *draw.entry;
            const uint16_t base = static_cast<uint16_t>(verts.size());
            const float c = std::cos(entry.rotation);
            const float s = std::sin(entry.rotation);
            for (const glm::vec2& uv : corners)
            {
                const glm::vec2 corner = uv - glm::vec2{0.5f};
                glm::vec2 rotated{c * corner.x - s * corner.y, s * corner.x + c * corner.y};
                glm::vec2 out_uv = uv;
                if (use_atlas)
                {
                    out_uv.x = (entry.atlas_tile * kNebulaAtlasStride + kNebulaAtlasGutter + 0.5f
                        + uv.x * (kNebulaAtlasTile - 1.0f)) / static_cast<float>(kNebulaAtlasWidth);
                    out_uv.y = (kNebulaAtlasGutter + 0.5f
                        + uv.y * (kNebulaAtlasTile - 1.0f)) / static_cast<float>(kNebulaAtlasHeight);
                }
                verts.push_back({entry.position, rotated, out_uv,
                    {entry.size, entry.color_val, entry.alpha, entry.light}, draw.proximity_fade});
            }
            for (uint16_t quad_index : quad_indices)
                indices.push_back(static_cast<uint16_t>(base + quad_index));
        }

        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;
        if (!Gpu3D::resolveTexture(device, texture, gpu_texture, sampler))
            continue;
        Gpu3D::drawNebulaBatch(device, stages, batch_buffer, verts.data(),
            static_cast<unsigned int>(verts.size()), indices.data(),
            static_cast<unsigned int>(indices.size()), gpu_texture, sampler,
            run[offset].proximity_fade, Gpu3D::currentBlend(),
            Gpu3D::currentDepthWrite());
    }
}

PreparedNebula prepareNebulaGpu(sp::ecs::Entity e, sp::Transform& transform, NebulaRenderer& nr, Gpu3D::NebulaBatchBuffer& batch_buffer)
{
    nr.generateCloudsFromSeed(e.getComponent<Zone>());
    if (nr.clouds.empty()) return {};

    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("billboardBatch");
    if (!device || !pass || !stages)
        return {};

    glm::vec2 nebula_pos = transform.getPosition();
    float dist_to_center = glm::length(nebula_pos - glm::vec2{camera_position.x, camera_position.y});
    const bool ortho_view = RenderSystem::current_orthographic;
    // Measure render_range from nebula's edge, fade out smoothly on non-ortho
    // views.
    float range_fade = 1.0f;
    if (!ortho_view && nr.render_range > 0.0f)
    {
        const float edge_dist = dist_to_center - nr.radius;
        if (edge_dist > nr.render_range)
            return {};
        const float fade_band = 0.1f * nr.render_range;
        if (edge_dist > nr.render_range - fade_band)
        {
            float t = std::clamp((nr.render_range - edge_dist) / fade_band, 0.0f, 1.0f);
            range_fade = t * t * (3.0f - 2.0f * t);
        }
    }
    float shell_alpha = dist_to_center <= nr.radius
        ? 1.0f
        : nr.radius / std::max(dist_to_center, 1.0f);
    shell_alpha *= range_fade;
    const float cloud_density = std::max(0.0f, nr.cloud_density);
    if (cloud_density <= 0.0f || shell_alpha <= 0.0f)
        return {};
    // Seeded clouds express density through their count, so keep per-cloud
    // opacity constant and only fade the volume shells when thinning them out.
    const bool seeded_clouds = nr.seed != 0;
    const float shell_density = seeded_clouds ? std::min(cloud_density, 1.0f) : cloud_density;

    const auto& lights = DynamicLightManager::getLights();
    glm::vec3 ring_center = glm::vec3(nebula_pos.x, nebula_pos.y, 0.0f);
    auto insideNebula = [&](const glm::vec2& light_pos_2d) {
        return glm::length(light_pos_2d - nebula_pos) <= nr.radius;
    };

    // Fade billboards out as visibility origin approaches them.
    const glm::vec2 proximity_fade{nr.visibility_distance * 0.1f, nr.visibility_distance * 0.33f};

    PreparedNebula prepared;
    prepared.batch_buffer = &batch_buffer;
    prepared.proximity_fade = proximity_fade;

    // Seeded clouds are rotated at random rotation, scripted clouds fall back
    // to a deterministic angle derived from the offset.
    auto cloudRotation = [](const NebulaRenderer::Cloud& cloud)
    {
        if (cloud.rotation >= 0.0f) return cloud.rotation;
        return glm::mod(cloud.offset.x * 1.73f + cloud.offset.y * 3.14f, 360.0f);
    };

    auto& entries = prepared.entries;

    // Shell billboards first
    if (shell_alpha > 0.001f)
    {
        for (int v = 0; v < 6; v++)
        {
            int tex_idx = v % static_cast<int>(nr.clouds.size());
            auto& cloud = nr.clouds[tex_idx];
            float volume_size = nr.radius * (0.3f + v * 0.15f);
            float volume_alpha = shell_alpha * 0.8f * (1.0f - v * 0.16f) * shell_density;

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

            if (!cloud.texture.ptr)
                cloud.texture.ptr = textureManager.getTexture(cloud.texture.name);
            if (!cloud.texture.ptr) continue;

            float rotation = glm::mod(cloudRotation(cloud) + v * 59.0f, 360.0f);
            entries.push_back({ring_center, volume_size, glm::radians(rotation),
                volume_color_val, volume_alpha, ring_light, cloud.texture.ptr,
                nebulaAtlasTile(cloud.texture.name),
                glm::length2(camera_position - ring_center)});
        }
    }

    prepared.shell_count = static_cast<int>(entries.size());

    // Precompute sort keys and projected sizes. Drop clouds behind the camera
    // or outside the viewport.
    const glm::mat4 projection = ShaderRegistry::getActiveProjection();
    const glm::mat4 view_projection = projection * ShaderRegistry::getActiveView();
    const float viewport_height_px = RenderSystem::current_viewport_pixel_size.y;
    const float proj_y_scale = std::abs(projection[1][1]);
    struct CloudCandidate
    {
        float dist2;
        int index;
        float diam_px;
    };
    static thread_local std::vector<CloudCandidate> candidates;

    candidates.clear();
    candidates.reserve(nr.clouds.size());

    for (int i = 0; i < static_cast<int>(nr.clouds.size()); i++)
    {
        glm::vec3 pos = ring_center + glm::vec3(nr.clouds[i].offset.x, nr.clouds[i].offset.y, nr.clouds[i].offset_z);
        glm::vec4 clip = view_projection * glm::vec4(pos, 1.0f);
        if (clip.w <= 0.0f) continue;

        glm::vec3 ndc = glm::vec3(clip) / clip.w;

        // Large screen-space margin to avoid popping partially visible clouds.
        const float margin = 2.0f * nr.clouds[i].size / std::max(clip.w, 1.0f);
        if (ndc.x < -1.0f - margin || ndc.x > 1.0f + margin
            || ndc.y < -1.0f - margin || ndc.y > 1.0f + margin)
            continue;
        const float dist2 = glm::length2(camera_position - pos);
        float diam_px = std::numeric_limits<float>::max();

        if (viewport_height_px > 0.0f)
        {
            diam_px = ortho_view
                ? nr.clouds[i].size * proj_y_scale * viewport_height_px * 0.5f
                : nr.clouds[i].size * proj_y_scale * viewport_height_px / (2.0f * std::max(clip.w, 1.0f));
        }

        candidates.push_back({dist2, i, diam_px});
    }
    std::sort(candidates.begin(), candidates.end(),
        [](const CloudCandidate& a, const CloudCandidate& b) { return a.dist2 > b.dist2; });

    // Crude LoD on distant nebulae as stable hash samples. Always keep clouds
    // projecting to 32px or more, and always draw shells.
    // TODO: There's gotta be a cheaper way to do this for this purpose.
    auto cloudHash = [](int index)
    {
        uint32_t x = static_cast<uint32_t>(index) * 2654435761u + 974634851u;
        x ^= x >> 15;
        x *= 2246822519u;
        x ^= x >> 13;
        return static_cast<float>((x >> 8) & 0xFFFFFFu) * (1.0f / 16777216.0f);
    };

    const float per_cloud_alpha = 0.6f * shell_alpha * (seeded_clouds ? 1.0f : cloud_density);
    for (const auto& cand : candidates)
    {
        const float keep_fraction = std::clamp(cand.diam_px / 32.0f, 0.03125f /* 1.0f / 32.0f */, 1.0f);
        if (keep_fraction < 1.0f && cloudHash(cand.index) >= keep_fraction)
            continue;

        auto& cloud = nr.clouds[cand.index];
        glm::vec3 cloud_pos = ring_center + glm::vec3(cloud.offset.x, cloud.offset.y, cloud.offset_z);

        // If we don't have a cloud texture, don't bother.
        if (!cloud.texture.ptr)
            cloud.texture.ptr = textureManager.getTexture(cloud.texture.name);
        if (!cloud.texture.ptr) continue;

        float cloud_light = 0.0f;
        for (const auto& light : lights)
        {
            glm::vec2 light_pos_2d{light.position.x, light.position.y};
            if (!insideNebula(light_pos_2d)) continue;

            const float dist = glm::length(cloud_pos - light.position);

            if (dist < light.radius)
            {
                float atten = 1.0f - dist / light.radius;
                cloud_light += light.intensity * atten * atten;
            }
        }
        cloud_light = std::min(cloud_light, 1.0f);

        float color_val = std::min(0.8f + cloud_light * 0.3f, 1.0f);
        float alpha = per_cloud_alpha;
        if (keep_fraction < 1.0f)
            alpha = 1.0f - std::pow(1.0f - alpha, 1.0f / keep_fraction);

        entries.push_back({
            cloud_pos, cloud.size, glm::radians(cloudRotation(cloud)),
            color_val, alpha, cloud_light, cloud.texture.ptr,
            nebulaAtlasTile(cloud.texture.name), cand.dist2
        });
    }

    if (entries.empty()) return prepared;

    prepared.use_atlas = getNebulaAtlasTexture() != nullptr
        && std::all_of(entries.begin(), entries.end(),
            [](const NebulaBatchEntry& entry)
            { return entry.atlas_tile >= 0; }
        );
    prepared.valid = true;

    return prepared;
}

void flushNebulaSegment(const PreparedNebula& prepared, size_t begin, size_t end)
{
    if (!prepared.valid || begin >= end || end > prepared.entries.size() || !prepared.batch_buffer)
        return;

    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("billboardBatch");
    if (!device || !pass || !stages) return;

    const auto& entries = prepared.entries;
    static thread_local std::vector<Gpu3D::NebulaBatchVertex> verts;
    static thread_local std::vector<uint16_t> indices;
    auto flush = [&](const std::vector<int>& order, sp::Texture* texture, bool use_atlas)
    {
        verts.clear();
        indices.clear();
        verts.reserve(order.size() * 4);
        indices.reserve(order.size() * 6);
        static const glm::vec2 corners[4] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};
        static const uint16_t quad_indices[6] = {0, 2, 1, 0, 3, 2};

        for (int entry_index : order)
        {
            const auto& entry = entries[entry_index];
            const uint16_t base = static_cast<uint16_t>(verts.size());
            const float c = std::cos(entry.rotation);
            const float s = std::sin(entry.rotation);
            for (const glm::vec2& uv : corners)
            {
                const glm::vec2 corner = uv - glm::vec2{0.5f};
                glm::vec2 rotated{c * corner.x - s * corner.y, s * corner.x + c * corner.y};
                glm::vec2 out_uv = uv;

                if (use_atlas)
                {
                    out_uv.x = (entry.atlas_tile * kNebulaAtlasStride + kNebulaAtlasGutter + 0.5f
                        + uv.x * (kNebulaAtlasTile - 1.0f)) / static_cast<float>(kNebulaAtlasWidth);
                    out_uv.y = (kNebulaAtlasGutter + 0.5f
                        + uv.y * (kNebulaAtlasTile - 1.0f)) / static_cast<float>(kNebulaAtlasHeight);
                }

                verts.push_back({entry.position, rotated, out_uv,
                    {entry.size, entry.color_val, entry.alpha, entry.light},
                    prepared.proximity_fade});
            }
            for (uint16_t quad_index : quad_indices)
                indices.push_back(static_cast<uint16_t>(base + quad_index));
        }

        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;

        if (!Gpu3D::resolveTexture(device, texture, gpu_texture, sampler))
            return;

        Gpu3D::drawNebulaBatch(device, stages, *prepared.batch_buffer, verts.data(),
            static_cast<unsigned int>(verts.size()), indices.data(),
            static_cast<unsigned int>(indices.size()), gpu_texture, sampler,
            prepared.proximity_fade, Gpu3D::currentBlend(), Gpu3D::currentDepthWrite());
    };

    // Indices are 16-bit: flush in chunks well below the 4-vert limit so
    // script/GM-supplied cloud lists of any size stay safe.
    auto flush_chunked = [&](const std::vector<int>& order, sp::Texture* texture, bool use_atlas)
    {
        constexpr int kMaxEntriesPerFlush = 8192;
        for (size_t offset = 0; offset < order.size(); offset += kMaxEntriesPerFlush)
        {
            const size_t count = std::min(order.size() - offset, static_cast<size_t>(kMaxEntriesPerFlush));
            std::vector<int> chunk(order.begin() + offset, order.begin() + offset + count);
            flush(chunk, texture, use_atlas);
        }
    };

    std::vector<int> segment;
    segment.reserve(end - begin);
    for (size_t n = begin; n < end; n++) segment.push_back(static_cast<int>(n));

    if (prepared.use_atlas)
    {
        if (auto* atlas = getNebulaAtlasTexture())
            flush_chunked(segment, atlas, true);
    }
    else
    {
        // Fallback for script-supplied clouds: one batch per texture,
        // preserving entry order within each texture.
        std::vector<std::pair<sp::Texture*, std::vector<int>>> groups;
        for (int entry_index : segment)
        {
            sp::Texture* texture = entries[entry_index].texture;
            auto it = std::find_if(groups.begin(), groups.end(),
                [texture](const auto& group) { return group.first == texture; });
            if (it == groups.end())
            {
                groups.push_back({texture, {}});
                it = groups.end() - 1;
            }
            it->second.push_back(entry_index);
        }
        for (auto& group : groups)
            flush_chunked(group.second, group.first, false);
    }
}

void renderNebulaGpu(sp::ecs::Entity e, sp::Transform& transform, NebulaRenderer& nr, Gpu3D::NebulaBatchBuffer& batch_buffer)
{
    auto prepared = prepareNebulaGpu(e, transform, nr, batch_buffer);
    if (prepared.valid)
        flushNebulaSegment(prepared, 0, prepared.entries.size());
}

void RenderSystem::renderNebulaOverlay()
{
    if (!SingularityRenderPass::isPassActive() || pending_overlay_nebulae.empty())
        return;
    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("billboardBatch");
    if (!device || !pass || !stages) return;

    std::stable_sort(pending_overlay_nebulae.begin(), pending_overlay_nebulae.end(),
        [](const OverlayNebulaEntry& a, const OverlayNebulaEntry& b) { return a.key > b.key; });

    static Gpu3D::NebulaBatchBuffer overlay_batch_buffer;
    Gpu3D::setPassState(Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off);
    std::vector<GlobalNebulaDraw> run;
    auto flush = [&]() {
        if (!run.empty())
            flushGlobalNebulaDraw(run, overlay_batch_buffer);
        run.clear();
    };
    for (const auto& draw : pending_overlay_nebulae)
    {
        if (!run.empty()
            && (run.back().texture != draw.texture || run.back().use_atlas != draw.use_atlas))
            flush();
        run.push_back({&draw.entry, draw.proximity_fade, draw.texture, draw.use_atlas});
    }
    flush();
    pending_overlay_nebulae.clear();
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

// GPU explosion path with opaque noise sphere with inner shell if electrical,
// alpha fire ring, additive billboard particles.
void renderExplosionGpu(sp::ecs::Entity e, sp::Transform& transform, ExplosionEffect& ee)
{
    // Scale explosion effect over time.
    float f = (1.0f - (ee.lifetime / ee.max_lifetime));
    float scale;

    // Cap regular explosion size to 5x (f / 0.2), electrical to 4x
    // (5 * 0.8)
    if (f < 0.2f)
        scale = ee.electrical ? f * 4.0f : f * 5.0f;
    else
    {
        if (ee.electrical)
            scale = Tween<float>::easeOutQuad(f, 0.2f, 1.0f, 0.8f, 1.0f);
        else scale = Tween<float>::easeOutQuad(f, 0.2f, 1.0f, 1.0f, 1.3f);
    }

    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
    if (!device || !pass || !commands) return;

    auto position = transform.getPosition();
    auto rotation = transform.getRotation();
    auto model_matrix = glm::translate(glm::identity<glm::mat4>(), glm::vec3{position.x, position.y, 0.0f});
    model_matrix = glm::rotate(model_matrix, glm::radians(rotation), glm::vec3{0.0f, 0.0f, 1.0f});
    auto explosion_matrix = glm::scale(model_matrix, glm::vec3(scale * ee.size));
    float time = engine->getElapsedTime() + e.getIndex() * 1.771f;

    auto drawSphere = [&](const glm::mat4& matrix)
    {
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("explosion");
        SDL_GPUGraphicsPipeline* pipeline = stages ? Gpu3D::getPipeline(device, stages,
            &Gpu3D::explosionLayout(), Gpu3D::Blend::Opaque, Gpu3D::DepthWrite::On,
            Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles) : nullptr;
        if (!pipeline) return;

        const string texture_filename = ee.electrical ? "texture/electric_sphere_texture.png" : "texture/explosion.png";
        sp::Texture* texture = textureManager.getTexture(texture_filename);
        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;
        if (!Gpu3D::resolveTexture(device, texture, gpu_texture, sampler))
        {
            LOG(Warning, "[renderExplosionGpu] ", texture_filename, " not found, explosion rendering failed.");
            return;
        }

        Mesh* m = Mesh::getMesh("mesh/sphere.obj");
        if (!m)
        {
            LOG(Warning, "[renderExplosionGpu] mesh/sphere.obj not found, explosion rendering failed.");
            return;
        }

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
                glm::vec3(random(-1, 1), random(-1, 1), random(-1, 1))
            ) * random(0.8f, 1.2f);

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
            texcoords[quad_offset + 0] = {0.0f, 1.0f};
            texcoords[quad_offset + 1] = {1.0f, 1.0f};
            texcoords[quad_offset + 2] = {1.0f, 0.0f};
            texcoords[quad_offset + 3] = {0.0f, 0.0f};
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
        if (!pass) return;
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
                vertices[1] = glm::vec3( 1, -1, 0);
                vertices[2] = glm::vec3( 1,  1, 0);
                vertices[3] = glm::vec3(-1,  1, 0);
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
                    if (!pass) return;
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

    // If there's nowhere to render, don't bother.
    if (!device || !pass || !commands || !stages) return;

    // If there's no texture to render, don't bother.
    SDL_GPUTexture* gpu_texture = nullptr;
    SDL_GPUSampler* sampler = nullptr;
    if (!Gpu3D::resolveTexture(
        device, textureManager.getTexture(bbr.texture), gpu_texture, sampler)
    ) return;

    // Place and rotate per the Transform.
    auto position = transform.getPosition();
    auto rotation = transform.getRotation();
    auto model_matrix = glm::translate(glm::identity<glm::mat4>(), glm::vec3{position.x, position.y, 0.0f});
    model_matrix = glm::rotate(model_matrix, glm::radians(rotation), glm::vec3{0.0f, 0.0f, 1.0f});

    Gpu3D::drawBillboard(device, stages, gpu_texture, sampler,
        glm::vec3(transform.getPosition(), 0.0f),
        glm::vec4(1.0f, 1.0f, 1.0f, bbr.size), 0.0f, {0.0f, 0.0f},
        glm::radians(rotation), Gpu3D::Blend::Alpha, Gpu3D::currentDepthWrite(), bbr.face_camera);
}
