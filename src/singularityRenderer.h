#pragma once

#include "ecs/entity.h"

#include <glm/gtc/type_precision.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <vector>

namespace sp { class RenderTarget; }
struct SDL_GPUTexture;

// Renders the combined effects of an in-game singularity (i.e. wormhole,
// black hole). Lensing bends the view of objects in front of and behind the
// singularity around its edges, black holes render an accretion disc that bends
// around the singularity's influence, and wormholes render a portal-like view
// of their destination point.
namespace SingularityRenderPass
{
    // Cap number of rendered singularity lensing effects.
    constexpr unsigned int MAX_SINGULARITIES = 8;
    // Cap number of rendered portal view effects.
    constexpr unsigned int MAX_PORTAL_VIEWS = 4;
    // Cap portal recursion (portal pointed at portal), after which fall back
    // to BillboardRender if present.
    constexpr unsigned int MAX_PORTAL_RECURSION = 2;
    // Scales shared with singularity.shader. Keep in sync with the shader
    // constants of the same names.
    constexpr float INFLUENCE_RADIUS_SCALE = 13.0f;
    constexpr float WORMHOLE_INFLUENCE_RADIUS_SCALE = 4.0f;
    constexpr float BLACK_HOLE_CORE_RADIUS_SCALE = 0.2f;
    constexpr float WORMHOLE_CORE_RADIUS_SCALE = 0.5f;
    constexpr float PORTAL_RADIUS_SCALE = 0.93f;

    // Per-viewport target banks, portal cache, and in-flight pass state.
    struct Context;
    Context* createContext();
    void destroyContext(Context* context);
    void beginViewportFrame(Context& context, glm::ivec2 viewport_size);
    void endViewportFrame(Context& context);
    void releaseContextResources(Context& context);

    struct ViewInfo
    {
        glm::vec3 camera_position{0.0f};
        glm::vec3 camera_right{1.0f, 0.0f, 0.0f};
        glm::vec3 camera_up{0.0f, 1.0f, 0.0f};
        glm::vec3 camera_forward{0.0f, 0.0f, 1.0f};
        float tan_half_fov = 1.0f;
        float aspect = 1.0f;
        float near_plane = 10.0f;
        float far_plane = 25000.0f;
        float time = 0.0f;
        glm::ivec2 viewport_origin{0, 0};
        glm::ivec2 viewport_size{1, 1};
        bool clear_background = false;
        glm::u8vec4 background_color{0, 0, 0, 255};
        bool oblique_clipped = false;
        glm::mat4 inverse_clip_projection{1.0f};
    };

    struct VisibleSingularity
    {
        sp::ecs::Entity entity;
        glm::vec3 position{0.0f};
        float radius = 0.0f;
        int type = 0; // 0 = black hole, 1 = wormhole
        float ring_inner_scale = 1.45f;
        float ring_outer_scale = 5.0f;
        float lensing_strength = 1.0f;
        float brightness = 1.0f;
        float glow_strength = 1.0f;
        float spin_speed = 1.0f;
        float screen_radius = 0.0f;
        glm::vec2 target_position{0.0f};
        bool has_target = false;
        bool portal_visible = false;
        int portal_slot = -1;
    };

    bool isEnabled();
    void setEnabled(bool enabled);

    std::vector<VisibleSingularity> collectVisible(const ViewInfo& view);

    // Skybox cubemaps used to sample lensed background pixels in world space.
    void setBackgroundSkybox(SDL_GPUTexture* global_cubemap,
        SDL_GPUTexture* local_cubemap, float local_factor);

    // Render the current 3D viewport into an offscreen target. Returns false
    // when the caller should render directly instead. When
    // destination_portal_slot is set, write the composite to that portal target
    // bank entry instead of the main render target.
    bool beginPass(Context& context, sp::RenderTarget& target,
        const std::vector<VisibleSingularity>& singularities, const ViewInfo& view,
        int view_depth = 0, int destination_portal_slot = -1);
    // Composite the offscreen target into the current render target through
    // the lensing shader. Returns false if compositing failed.
    bool finishPass();
    bool isPassActive();
    void setPassDepthInfo(float far_plane, const glm::mat4& inverse_clip_projection,
        bool oblique_clipped);

    // Render transparent overlays (engine thrusters, particles) into a
    // separate target so the singularity shader can composite them on top of
    // the lensed scene without treating them as opaque foreground.
    bool beginOverlayPass();
    void endOverlayPass();

    // Offscreen targets used for wormholes' target-coordinate views.
    // Portal views at each recursion depth are rendered before the pass that
    // samples them. Depth is the portal recursion level (1..max_portal_recursion).
    void resetPortalViews(Context& context, int depth);
    void resetPortalView(Context& context, int depth, int slot);
    bool beginPortalView(Context& context, sp::RenderTarget& target, int depth, int slot,
        const ViewInfo& view);
    void endPortalView(int depth, int slot);
    void markPortalUsed(Context& context, int depth, int slot);
    bool isPortalReady(Context& context, int depth, int slot);

    bool isSuppressed(sp::ecs::Entity entity);
    // True when a world-space point (e.g. a nebula cloud billboard) lies
    // between the active camera and any visible singularity.
    bool isInFrontOfSingularity(const glm::vec3& position);
    void shutdown();
}
