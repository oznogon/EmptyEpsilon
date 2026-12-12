#pragma once

#include "gui/gui2_element.h"
#include "gui/theme.h"
#include "engine.h"
#include "gestureTracker.h"

#include <algorithm>

class GuiMissileTubeControls;
class TargetsContainer;
class Waypoints;

class GuiRadarView : public GuiElement
{
public:
    enum ERadarStyle
    {
        Rectangular,
        Circular,
        CircularMasked
    };
    enum EFogOfWarStyle
    {
        NoFogOfWar,
        NebulaFogOfWar,
        FriendlysShortRangeFogOfWar
    };

    typedef std::function<void(sp::io::Pointer::Button button, glm::dvec2 position)> bpfunc_t;
    typedef std::function<void(glm::dvec2 position)> pfunc_t;
    typedef std::function<void(float value, glm::vec2 position)> fpfunc_t;
private:
    class GhostDot
    {
    public:
        constexpr static float total_lifetime = 60.0f;

        glm::dvec2 position{};
        float end_of_life;

        GhostDot(glm::dvec2 pos) : position(pos), end_of_life(engine->getElapsedTime() + total_lifetime) {}
    };
    std::vector<GhostDot> ghost_dots;
    float next_ghost_dot_update = 0.0f;

    TargetsContainer* targets = nullptr;
    GuiMissileTubeControls* missile_tube_controls = nullptr;
    sp::ecs::Entity target_projection_entity;
    std::function<bool()> target_projection_manual_aim_func;
    std::function<float()> target_projection_angle_func;

    glm::dvec2 view_position{0.0, 0.0};
    float view_rotation = 0.0f;
    sp::ecs::Entity auto_center_target;
    bool track_my_spaceship = true;
    bool auto_center_on_ship = true;
    bool auto_rotate_on_ship = false;
    bool auto_distance = false;
    float distance = 5000.0f;
    bool long_range = false;
    bool show_ghost_dots = false;
    bool show_waypoints = false;
    bool show_target_projection = false;
    bool show_missile_tubes = false;
    bool show_callsigns = false;
    bool show_heading_indicators = false;
    bool show_game_master_data = false;
    bool show_shields = true;
    bool show_beam_arcs = true;
    bool show_ai_targets = true;
    float range_indicator_step_size = 0.0f;
    float sector_grid_opacity = 1.0f;
    float radar_trace_opacity = 1.0f;
    uint8_t background_alpha = 255;
    ERadarStyle style = Circular;
    EFogOfWarStyle fog_style = NoFogOfWar;
    bpfunc_t mouse_down_func = nullptr;
    pfunc_t mouse_drag_func = nullptr;
    pfunc_t mouse_up_func = nullptr;
    fpfunc_t mouse_wheel_func;
    GestureTracker gesture_tracker;
    bool enable_gestures = true;
    bool gesture_was_active = false;
    float gesture_start_distance = 0.0f;
    float gesture_start_pinch = 0.0f;
    float gesture_prev_pinch = 0.0f;
    glm::vec2 gesture_start_centroid{0.0f, 0.0f};
    float min_zoom_distance = 100.0f;
    float max_zoom_distance = 1000000.0f;
    // Overlay callback
    std::function<void(sp::RenderTarget&)> overlay_func;

    const GuiThemeStyle* radar_style = theme->getStyle("radar");
    const GuiThemeStyle* radar_outline_style = theme->getStyle("radar.outline");
    const GuiThemeStyle* radar_sector_grid_style = theme->getStyle("radar.sector_grid");
    const GuiThemeStyle* radar_range_indicators_style = theme->getStyle("radar.range_indicators");
    const GuiThemeStyle* ship_waypoint_style = theme->getStyle("ship_waypoint");
    const GuiThemeStyle* ship_waypoint_background_style = theme->getStyle("ship_waypoint.background");
    const GuiThemeStyle* ship_waypoint_text_style = theme->getStyle("ship_waypoint.text");
    const GuiThemeStyle* ship_waypoint_set2_style = theme->getStyle("ship_waypoint_set2");
    const GuiThemeStyle* ship_waypoint_set2_background_style = theme->getStyle("ship_waypoint_set2.background");
    const GuiThemeStyle* ship_waypoint_set2_text_style = theme->getStyle("ship_waypoint_set2.text");
    const GuiThemeStyle* ship_waypoint_set3_style = theme->getStyle("ship_waypoint_set3");
    const GuiThemeStyle* ship_waypoint_set3_background_style = theme->getStyle("ship_waypoint_set3.background");
    const GuiThemeStyle* ship_waypoint_set3_text_style = theme->getStyle("ship_waypoint_set3.text");
    const GuiThemeStyle* ship_waypoint_set4_style = theme->getStyle("ship_waypoint_set4");
    const GuiThemeStyle* ship_waypoint_set4_background_style = theme->getStyle("ship_waypoint_set4.background");
    const GuiThemeStyle* ship_waypoint_set4_text_style = theme->getStyle("ship_waypoint_set4.text");
public:
    GuiRadarView(GuiContainer* owner, string id, TargetsContainer* targets);
    GuiRadarView(GuiContainer* owner, string id, float distance, TargetsContainer* targets);

    virtual void onDraw(sp::RenderTarget& target) override;

    GuiRadarView* setDistance(float distance) { this->distance = distance; return this; }
    float getDistance() { return distance; }
    GuiRadarView* setRangeIndicatorStepSize(float step) { range_indicator_step_size = step; return this; }
    GuiRadarView* setSectorGridOpacity(float opacity) { sector_grid_opacity = std::clamp(opacity, 0.0f, 1.0f); return this; }
    GuiRadarView* setRadarTraceOpacity(float opacity) { radar_trace_opacity = std::clamp(opacity, 0.0f, 1.0f); return this; }
    GuiRadarView* longRange() { long_range = true; return this; }
    GuiRadarView* shortRange() { long_range = false; return this; }
    GuiRadarView* enableGhostDots() { show_ghost_dots = true; return this; }
    GuiRadarView* disableGhostDots() { show_ghost_dots = false; return this; }
    GuiRadarView* enableWaypoints() { show_waypoints = true; return this; }
    GuiRadarView* disableWaypoints() { show_waypoints = false; return this; }
    bool getWaypoints() { return show_waypoints; }
    GuiRadarView* enableTargetProjections(GuiMissileTubeControls* missile_tube_controls) { show_target_projection = true; this->missile_tube_controls = missile_tube_controls; return this; }
    GuiRadarView* enableTargetProjections(std::function<bool()> manual_aim_func, std::function<float()> angle_func) { show_target_projection = true; target_projection_manual_aim_func = manual_aim_func; target_projection_angle_func = angle_func; return this; }
    GuiRadarView* disableTargetProjections() { show_target_projection = false; return this; }
    GuiRadarView* setTargetProjectionEntity(sp::ecs::Entity entity) { target_projection_entity = entity; return this; }
    GuiRadarView* enableMissileTubeIndicators() { show_missile_tubes = true; return this; }
    GuiRadarView* disableMissileTubeIndicators() { show_missile_tubes = false; return this; }
    GuiRadarView* enableCallsigns() { show_callsigns = true; return this; }
    GuiRadarView* disableCallsigns() { show_callsigns = false; return this; }
    GuiRadarView* showCallsigns(bool value) { show_callsigns = value; return this; }
    bool getCallsigns() { return show_callsigns; }
    GuiRadarView* enableHeadingIndicators() { show_heading_indicators = true; return this; }
    GuiRadarView* disableHeadingIndicators() { show_heading_indicators = false; return this; }
    GuiRadarView* gameMaster() { show_game_master_data = true; return this; }
    GuiRadarView* setShieldsVisible(bool visible) { show_shields = visible; return this; }
    GuiRadarView* setBeamArcsVisible(bool visible) { show_beam_arcs = visible; return this; }
    GuiRadarView* setAITargetsVisible(bool visible) { show_ai_targets = visible; return this; }
    GuiRadarView* setBackgroundAlpha(uint8_t background_alpha) { this->background_alpha = background_alpha; return this; }
    GuiRadarView* setStyle(ERadarStyle style) { this->style = style; return this; }
    GuiRadarView* setFogOfWarStyle(EFogOfWarStyle style) { this->fog_style = style; return this; }
    bool getAutoCentering() { return auto_center_on_ship; }
    GuiRadarView* setAutoCentering(bool value) { this->auto_center_on_ship = value; return this; }
    sp::ecs::Entity getAutoCenterTarget() { return auto_center_target; }
    GuiRadarView* setAutoCenterTarget(sp::ecs::Entity target) { this->auto_center_target = target; this->track_my_spaceship = false; return this; }
    bool getAutoRotating() { return auto_rotate_on_ship; }
    GuiRadarView* setAutoRotating(bool value) { this->auto_rotate_on_ship = value; return this; }
    GuiRadarView* setCallbacks(bpfunc_t mouse_down_func, pfunc_t mouse_drag_func, pfunc_t mouse_up_func, fpfunc_t mouse_wheel_func) { this->mouse_down_func = mouse_down_func; this->mouse_drag_func = mouse_drag_func; this->mouse_up_func = mouse_up_func; this->mouse_wheel_func = mouse_wheel_func; return this; }
    // Define the overlay callback function. This passes the onDraw()
    // RenderTarget and runs near the end of the frame.
    GuiRadarView* setOverlayCallback(std::function<void(sp::RenderTarget&)> f) { overlay_func = f; return this; }
    float getScale() { return std::min(rect.size.x, rect.size.y) / 2.0f / distance; }
    GuiRadarView* setViewPosition(glm::dvec2 view_position) { this->view_position = view_position; return this; }
    glm::dvec2 getViewPosition() { return view_position; }
    GuiRadarView* setViewRotation(float view_rotation) { this->view_rotation = view_rotation; return this; }
    float getViewRotation() { return view_rotation; }
    GuiRadarView* setGesturesEnabled(bool enabled) { this->enable_gestures = enabled; return this; }
    GuiRadarView* setZoomBounds(float min_distance, float max_distance) { this->min_zoom_distance = min_distance; this->max_zoom_distance = max_distance; return this; }

    glm::vec2 worldToScreen(glm::dvec2 world_position);
    glm::dvec2 screenToWorld(glm::vec2 screen_position);

    virtual bool onMouseDown(sp::io::Pointer::Button button, glm::vec2 position, sp::io::Pointer::ID id) override;
    virtual void onMouseDrag(glm::vec2 position, sp::io::Pointer::ID id) override;
    virtual void onMouseUp(glm::vec2 position, sp::io::Pointer::ID id) override;
    virtual bool onMouseWheelScroll(glm::vec2 position, float value) override;
private:
    void updateGhostDots();

    void drawBackground(sp::RenderTarget& target);
    void drawSectorGrid(sp::RenderTarget& target);
    void drawNebulaBlockedAreas(sp::RenderTarget& target);
    void drawNoneFriendlyBlockedAreas(sp::RenderTarget& target);
    void drawFriendlyNotVisibleAreas(sp::RenderTarget& target);
    void drawGhostDots(sp::RenderTarget& target);
    void drawWaypoints(sp::RenderTarget& target);
    void drawAllPlayerWaypoints(sp::RenderTarget& target);
    void drawWaypointSetForShip(sp::RenderTarget& renderer, Waypoints* waypoints, int set_id, const GuiThemeStyle* sprite_style, const GuiThemeStyle* bg_style, const GuiThemeStyle* text_style, bool show_route, const string& owner_label = "", glm::u8vec4 owner_label_color = {0,0,0,0});
    void drawRangeIndicators(sp::RenderTarget& target);
    void drawTargetProjections(sp::RenderTarget& target);
    void drawMissileTubes(sp::RenderTarget& target);
    void drawObjects(sp::RenderTarget& target);
    void drawTargets(sp::RenderTarget& target);
    void drawHeadingIndicators(sp::RenderTarget& target);
};
