#pragma once

#include "gui/gui2_element.h"
#include "systems/rendering.h"
#include "singularityRenderer.h"

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

struct SDL_GPUBuffer;

class GuiViewport3D : public GuiElement
{
    bool show_callsigns = false;
    bool show_headings = false;
    bool show_spacedust = false;

    glm::mat4 projection_matrix;
    glm::mat4 view_matrix;
    SingularityRenderPass::Context* singularity_context = nullptr;

    float base_fov; // set by main_screen_camera_fov preference on init
    float fov_modifier = 0.0f;

protected:
    // Starbox
    // GPU mirrors: static cube buffers + per-skybox cubemaps.
    SDL_GPUBuffer* gpu_starbox_vertex = nullptr;
    SDL_GPUBuffer* gpu_starbox_index = nullptr;
    SDL_GPUBuffer* gpu_quad_dynamic = nullptr;
    SDL_GPUBuffer* gpu_quad_index = nullptr;

    // Spacedust
    static constexpr size_t spacedust_particle_count = 2048;
    SDL_GPUBuffer* gpu_spacedust_buffer = nullptr;
    SDL_GPUBuffer* gpu_spacedust_signs = nullptr;
    glm::vec3 spacedust_last_camera_position{0.0f};
    float spacedust_last_camera_time = 0.0f;
    glm::mat4 spacedust_last_rotation{1.0f};
    bool spacedust_camera_history_valid = false;

public:
    // Per-view camera state. The renderer still consumes the legacy global
    // camera variables during a draw, but renderSceneContents synchronizes
    // them from the active viewport so multiple windows do not share a camera.
    glm::vec3 camera_position{0.0f};
    float camera_yaw = 0.0f;
    float camera_pitch = 0.0f;
    float camera_roll = 0.0f;

    GuiViewport3D(GuiContainer* owner, string id);
    virtual ~GuiViewport3D();

    virtual void onDraw(sp::RenderTarget& target) override;

    GuiViewport3D* setCallsignVisibility(bool is_visible) { show_callsigns = is_visible; return this; }
    bool areCallsignsVisible() const { return show_callsigns; }
    GuiViewport3D* showCallsigns() { return setCallsignVisibility(true); }
    GuiViewport3D* toggleCallsigns() { return setCallsignVisibility(!areCallsignsVisible()); }
    GuiViewport3D* showHeadings() { show_headings = true; return this; }
    GuiViewport3D* hideHeadings() { show_headings = false; return this; }
    GuiViewport3D* showSpacedust() { show_spacedust = true; return this; }
    GuiViewport3D* hideSpacedust() { show_spacedust = false; return this; }

    float getModifiedFoV() { return base_fov + fov_modifier; }
    float getFoVModifier() { return fov_modifier; }
    float getBaseFoV() { return base_fov; }

    // base_fov set by main_screen_camera_fov preference on Viewport init
    float modifyFoV(float modifier) { fov_modifier = std::clamp(base_fov + modifier, 30.0f, 140.0f) - base_fov; return fov_modifier; }
    void setProjectionType(ProjectionType type) { projection_type = type; }
    // Explicit orthographic half-height. Overrides the value derived from the
    // camera distance and field of view when greater than zero.
    void setOrthographicViewHeight(float half_height) { orthographic_view_height = std::max(half_height, 0.0f); }
    void setFarPlaneOverride(float distance) { far_plane_override = std::max(distance, 0.0f); }
    void setStarboxEnabled(bool enabled) { starbox_enabled = enabled; }
    void setFogEnabled(bool enabled) { fog_enabled = enabled; }
    void setIgnoreNebulaOcclusion(bool ignore) { ignore_nebula_occlusion = ignore; }
    void setBackgroundColor(glm::u8vec4 color) { background_color = color; clear_background = true; }
private:
    struct SceneAtmosphere
    {
        struct NebulaInfo
        {
            glm::vec2 position;
            float radius;
            float fog_transition_distance;
            glm::vec3 fog_color;
            float visibility_distance;
        };

        std::vector<NebulaInfo> nebula_infos;
        float nebula_fog_factor = 0.0f;
        glm::vec3 nebula_fog_color{0.0f};
        float in_nebula_visibility_distance = 0.0f;
        float effective_fog_distance = 0.0f;
        float far_plane = 25000.0f;
    };

    struct PortalClipPlane
    {
        glm::vec3 point{0.0f};
        glm::vec3 normal{1.0f, 0.0f, 0.0f};
        bool active = false;
    };

    struct PortalCacheKey
    {
        glm::vec3 camera_position{0.0f};
        glm::vec3 camera_right{0.0f};
        glm::vec3 camera_up{0.0f};
        glm::vec3 camera_forward{0.0f};
        float tan_half_fov = 0.0f;
        float aspect = 0.0f;
        float near_plane = 0.0f;
        glm::ivec2 viewport_size{0};
        glm::vec2 target_position{0.0f};
        float radius = 0.0f;

        bool operator==(const PortalCacheKey& other) const
        {
            return camera_position == other.camera_position
                && camera_right == other.camera_right
                && camera_up == other.camera_up
                && camera_forward == other.camera_forward
                && tan_half_fov == other.tan_half_fov
                && aspect == other.aspect
                && near_plane == other.near_plane
                && viewport_size == other.viewport_size
                && target_position == other.target_position
                && radius == other.radius;
        }
    };

    struct TopPortalSlot
    {
        sp::ecs::Entity entity;
        bool has_image = false;
        bool key_valid = false;
        PortalCacheKey key;
        uint64_t last_refresh = 0;
    };

    TopPortalSlot portal_slots[SingularityRenderPass::MAX_PORTAL_VIEWS];
    uint64_t portal_cache_frame = 0;
    glm::ivec2 last_viewport_pixel_size{0};

    SceneAtmosphere computeSceneAtmosphere(const glm::vec3& view_camera_position);
    std::vector<SingularityRenderPass::VisibleSingularity> prepareSingularityView(
        sp::RenderTarget& renderer, const SingularityRenderPass::ViewInfo& view_info,
        const glm::mat4& view_matrix, float camera_fov, ProjectionType projection_type,
        float ortho_height, float ortho_width, bool ignore_nebula_occlusion,
        int view_depth, PortalClipPlane parent_clip_plane);
    void renderSceneContents(const SceneAtmosphere& atmosphere,
        const glm::vec3& render_camera_position, const glm::mat4& render_view_matrix,
        const glm::mat4& render_projection_matrix, const glm::mat4& render_clip_projection_matrix,
        float camera_fov, ProjectionType render_projection_type,
        float ortho_height, float ortho_width, float far_plane,
        bool ignore_nebula_occlusion, const glm::vec2& viewport_pixel_size,
        bool allow_engine_particles, bool draw_spacedust,
        const glm::vec4* view_space_clip_plane = nullptr);

    glm::vec3 worldToScreen(sp::RenderTarget& window, glm::vec3 world);

    ProjectionType projection_type = ProjectionType::Perspective;
    float orthographic_view_height = 0.0f;
    float far_plane_override = 0.0f;
    bool starbox_enabled = true;
    bool fog_enabled = true;
    bool ignore_nebula_occlusion = false;
    bool clear_background = false;
    glm::u8vec4 background_color{0, 0, 0, 255};
};
