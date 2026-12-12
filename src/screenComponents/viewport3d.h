#pragma once

#include "gui/gui2_element.h"
#include "systems/rendering.h"

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>

struct SDL_GPUBuffer;

class GuiViewport3D : public GuiElement
{
    bool show_callsigns = false;
    bool show_headings = false;
    bool show_spacedust = false;

    glm::mat4 projection_matrix;
    glm::mat4 view_matrix;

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
    glm::dvec3 spacedust_last_camera_position{0.0};
    float spacedust_last_camera_time = 0.0f;
    glm::mat4 spacedust_last_rotation{1.0f};
    bool spacedust_camera_history_valid = false;

public:
    GuiViewport3D(GuiContainer* owner, string id);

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
    glm::vec3 worldToScreen(sp::RenderTarget& window, glm::dvec3 world);

    ProjectionType projection_type = ProjectionType::Perspective;
    float orthographic_view_height = 0.0f;
    float far_plane_override = 0.0f;
    bool starbox_enabled = true;
    bool fog_enabled = true;
    bool ignore_nebula_occlusion = false;
    bool clear_background = false;
    glm::u8vec4 background_color{0, 0, 0, 255};
};
