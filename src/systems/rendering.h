#pragma once

#include <ecs/entity.h>
#include <ecs/query.h>
#include <ecs/system.h>
#include <functional>
#include "components/collision.h"
#include "components/rendering.h"
#include "components/radarblock.h"
#include "components/zone.h"
#include "main.h"
#include "systems/radar.h"
#include "gpuRender3D.h"
#include <glm/geometric.hpp>

enum class ProjectionType
{
    Perspective,
    Orthographic
};

template<typename COMPONENT, bool TRANSPARENT> class Render3DInterface {
public:
    Render3DInterface();
    virtual void render3D(sp::ecs::Entity e, sp::Transform& transform, COMPONENT& component) = 0;
};

class RenderSystem
{
public:
    template<typename COMPONENT, bool TRANSPARENT> static void add3DHandler(Render3DInterface<COMPONENT, TRANSPARENT>* rif) {
        render_handlers.push_back({rif, &RenderSystem::findRenderObjects<COMPONENT, TRANSPARENT>});
    }

    // Keep the world near plane far enough from zero that the 24-bit depth
    // buffer retains useful resolution at long draw distances.
    // SDL GPU gives us a 32-bit buffer but macOS and Meta are well-designed
    // software so they crash immediately if you try to use it.
    static constexpr float near_plane = 10.0f;
    void render3D(float aspect, float camera_fov,
        ProjectionType projection_type = ProjectionType::Perspective,
        float far_plane = 25000.0f, float orthographic_height = 0.0f,
        bool ignore_nebula_occlusion = false,
        glm::vec2 viewport_pixel_size = {0.0f, 0.0f},
        const glm::vec4* view_space_clip_plane = nullptr,
        glm::mat4* out_scene_projection = nullptr,
        float* out_scene_far_plane = nullptr,
        bool* out_oblique_clip_applied = nullptr);
    // Set by render3D() for the current frame; consumed by nebula LoD.
    static bool current_orthographic;
    static glm::vec2 current_viewport_pixel_size;
    // Set by render3D() from its ignore_nebula_occlusion argument; checked
    // by isOccludedByNebula so particle rendering follows the same opt-out.
    static bool current_ignore_nebula_occlusion;
    struct NebulaOccluder {
        glm::vec2 position;
        float occlusion_radius = 0.0f;
        bool use_polygon = false;
        std::vector<glm::vec2> outline;
    };
    static void refreshNebulaCache();
    static bool isOccludedByNebula(glm::vec2 source, glm::vec2 target);
    static bool isOccludedByNebula(glm::vec2 source, glm::vec2 target,
                                   const std::vector<NebulaOccluder>& occluders);
    // Draws nebula clouds that lie between the camera and a singularity into
    // the singularity overlay target so they composite in front of lensing.
    static void renderNebulaOverlay();
    static std::function<void()> post_opaque_render;
private:
    // Cotangents of the steepest (bottom-edge) and shallowest (top-edge) view
    // rays. The per-object tests fold the object radius in as a height margin:
    // a radius-r object reaches r above the plane, so the plane-only cutoff
    // (which wrongly culled tall close objects, making them pop as the camera
    // tilts) is adjusted per object instead of precomputed.
    float near_depth_cot;
    float far_depth_cot;
    // False when the corresponding edge looks past the plane (nothing to cull
    // on that side) or the camera is at/below the plane.
    bool cull_near;
    bool cull_far;
    glm::vec2 view_vector;
    struct RenderEntry {
        sp::ecs::Entity entity;
        float depth;
        bool transparent;
        void* rif;
        sp::Transform* transform;
        void* component_ptr;
        void (*call_rif)(void* rif_ptr, sp::ecs::Entity e, sp::Transform& transform, void* component_ptr);
    };
    std::vector<std::vector<RenderEntry>> render_lists;

    template<typename COMPONENT, bool TRANSPARENT> void findRenderObjects(void* rif_ptr) {
        for(auto [entity, t, transform] : sp::ecs::Query<COMPONENT, sp::Transform>())
        {
            float depth = glm::dot(view_vector, transform.getPosition() - glm::vec2(camera_position.x, camera_position.y));
            float radius = 5000.0f;
            if (auto physics = entity.template getComponent<sp::Physics>())
                radius = physics->getSize().x;
            if (auto nr = entity.template getComponent<NebulaRenderer>())
                radius = std::max(radius, nr->radius);
            if (auto zone = entity.template getComponent<Zone>())
                radius = std::max(radius, zone->radius);
            // Near/bottom-edge test with object height: the bottom ray meets
            // the plane at depth z * cot, but an object of radius r reaches r
            // above the plane, so it stays visible while
            // depth + r >= (z - r) * cot. Objects at least as tall as the
            // camera is high can never hide fully below the frustum.
            if (cull_near && camera_position.z > radius
                && depth + radius < (camera_position.z - radius) * near_depth_cot)
                continue;
            // Far/top-edge test, symmetric: tall objects beyond the
            // plane-only cutoff can still poke up into the frustum.
            if (cull_far && depth - radius > (camera_position.z + radius) * far_depth_cot)
                continue;
            if (depth > 0 && radius / depth < 1.0f / 500)
                continue;
            int render_list_index = std::max(0, int((depth + radius) / 25000));
            while(render_list_index >= int(render_lists.size()))
                render_lists.emplace_back();
            render_lists[render_list_index].push_back({entity, depth, TRANSPARENT, rif_ptr, &transform, &t, [](void* rif_ptr, sp::ecs::Entity e, sp::Transform& transform, void* comp_ptr) {
                auto rif = reinterpret_cast<Render3DInterface<COMPONENT, TRANSPARENT>*>(rif_ptr);
                auto comp = reinterpret_cast<COMPONENT*>(comp_ptr);
                rif->render3D(e, transform, *comp);
            }});
        }
    }

    struct RenderHandler {
        void* rif;
        void (RenderSystem::* func)(void* rif);
    };
    static std::vector<RenderHandler> render_handlers;
    static std::vector<NebulaOccluder> nebula_occluder_cache;
};

template<typename COMPONENT, bool TRANSPARENT> Render3DInterface<COMPONENT, TRANSPARENT>::Render3DInterface() { RenderSystem::add3DHandler(this); }

// FIX: This is obviously not the right place to define these utility functions
glm::mat4 calculateModelMatrix(glm::vec2 position, float rotation, glm::vec3 mesh_offset, float scale);
glm::vec3 calculateEngineEmitterPosition(
    const sp::Transform& transform,
    float bank_angle,
    const EngineEmitter::Emitter& emitter);

class ImpulseEngine;
struct EngineThrusterScale
{
    float radius;
    float length;
    float particle_lifetime;
    float color_intensity;
    float opacity;
};
EngineThrusterScale calculateEngineThrusterScale(ImpulseEngine& impulse, float emitter_scale, float time, float phase_offset);

// Per-draw overrides for the GPU mesh path. World rendering passes none.
struct MeshDrawOptions
{
    // Replaces the component's base map for this draw (debug model view).
    sp::Texture* base_texture = nullptr;
    bool use_normal_map = true;
    bool use_mipmaps = true;
    // Debug model view supplies its own light directions; world rendering
    // derives them from the scene light offsets.
    bool override_light_directions = false;
    glm::vec3 ambient_light_direction{0.0f};
    glm::vec3 specular_light_direction{0.0f};
    // Model previews use a mirrored view matrix; that reverses triangle
    // winding, so backface culling must be disabled for them.
    bool cull_backfaces = true;
    // Isolated preview cameras do not share the scene's main-pass depth
    // contents; allow them to render without depth testing.
    bool disable_depth_test = false;
};

// Variant selection for the GPU pipeline path.
ShaderRegistry::Shaders lookUpShaderId(MeshRenderComponent& mrc,
    bool use_normal_map = true, bool has_base_texture = true);
void renderMeshGpu(MeshRenderComponent& mrc, const glm::mat4& model_matrix,
    int blend, int depth_write, float time, const MeshDrawOptions* options = nullptr);

class MeshRenderSystem : public sp::ecs::System, public Render3DInterface<MeshRenderComponent, false>
{
public:
    void update(float delta) override;
    void render3D(sp::ecs::Entity e, sp::Transform& transform, MeshRenderComponent& mrc) override;
};

class NebulaRenderSystem : public sp::ecs::System, public Render3DInterface<NebulaRenderer, true>
{
public:
    void update(float delta) override;
    void render3D(sp::ecs::Entity e, sp::Transform& transform, NebulaRenderer& nr) override;
    // Batched cloud geometry buffers, grown to the largest nebula drawn.
    Gpu3D::NebulaBatchBuffer batch_buffer;
};

class ExplosionRenderSystem : public sp::ecs::System, public Render3DInterface<ExplosionEffect, true>, public RenderRadarInterface<ExplosionEffect, 15, RadarRenderSystem::FlagNone>
{
public:
    void update(float delta) override;
    void render3D(sp::ecs::Entity e, sp::Transform& transform, ExplosionEffect& ee) override;
    void renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity entity, glm::vec2 screen_position, float scale, float rotation, ExplosionEffect& explosion) override;
};

class BillboardRenderSystem : public sp::ecs::System, public Render3DInterface<BillboardRenderer, true>
{
public:
    void update(float delta) override;
    void render3D(sp::ecs::Entity e, sp::Transform& transform, BillboardRenderer& bbr) override;
};
