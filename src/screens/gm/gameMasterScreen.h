#pragma once

#include "engine.h"
#include "Updatable.h"

#include <functional>

#include "gui/gui2_scrollcontainer.h"
#include "gui/gui2_scrolltextcontainer.h"
#include "gui/gui2_canvas.h"
#include "gui/gui2_overlay.h"
#include "screenComponents/targetsContainer.h"

class GuiEntityTweak;
class GuiRadarView;
class GuiRadarZoomSlider;
class GuiViewport3D;
class GuiOverlay;
class GuiSelector;
class GuiKeyValueDisplay;
class GuiListbox;
class GuiButton;
class GuiToggleButton;
class GameMasterChatDialog;
class GuiObjectCreationView;
class GuiGlobalMessageEntryView;
class GuiHotkeyHelpOverlay;
class GuiPanel;
class GuiScrollContainer;
class GuiScrollFormattedText;

class GameMasterScreen : public GuiCanvas, public Updatable
{
private:
    const float MIN_ZOOM_DISTANCE = 1000.0f;
    const float MAX_ZOOM_DISTANCE = 1000000.0f;
    const float LONG_RANGE_DISTANCE = 50000.0f;
    const float SHORT_RANGE_DISTANCE = 10000.0f;

    TargetsContainer targets;
    sp::ecs::Entity target;
    GuiRadarView* main_radar;
    GuiViewport3D* viewport_3d = nullptr;
    GuiToggleButton* view_3d_button = nullptr;
    bool view_3d_available = false;
    bool view_3d_enabled = false;
    GuiOverlay* box_selection_overlay;
    GuiSelector* faction_selector;

    GuiElement* chat_layer;
    std::vector<GameMasterChatDialog*> chat_dialog_per_ship;
    GuiGlobalMessageEntryView* global_message_entry;
    GuiObjectCreationView* object_creation_view;
    GuiEntityTweak* tweak_dialog;

    GuiScrollContainer* info_layout;
    std::vector<GuiKeyValueDisplay*> info_items;
    GuiKeyValueDisplay* info_clock;
    GuiListbox* gm_script_options;
    GuiElement* order_layout;
    GuiButton* player_comms_hail;
    GuiButton* global_message_button;
    GuiToggleButton* pause_button;
    GuiSelector* game_time_scale;
    GuiToggleButton* intercept_comms_button;
    GuiButton* tweak_button;
    GuiRadarZoomSlider* zoom_slider;
    GuiButton* copy_scenario_button;
    GuiButton* copy_selected_button;
    GuiSelector* player_ship_selector;

    GuiPanel* message_frame;
    GuiScrollFormattedText* message_text;
    GuiButton* message_close_button;

    GuiHotkeyHelpOverlay* keyboard_help;

    enum class ClickAndDragState
    {
        None,
        DragViewOrOrder,
        DragView,
        ClickSelectOrBoxSelect,
        BoxSelect,
        ClickSelectOrDragObjects,
        DragObjects,
        CreateWithDrag
    } click_and_drag_state = ClickAndDragState::None;

    glm::vec2 drag_start_position{};
    glm::vec2 drag_previous_position{};

    // Treat cursor mode as bitwise, since modifier keys can apply multiple
    // simultaneous states.
    enum class GMCursorMode : unsigned
    {
        None = 0,
        SelectArea = 1 << 0,     // Drag mode, BoxSelect
        SelectShips = 1 << 1,    // Ctrl: filter box select to ships/STBOs
        SelectFaction = 1 << 2,  // Alt: filter box select to same faction
        AddToSelection = 1 << 3, // Shift: add box select to current selection
        CreateEntity = 1 << 4,   // GM click pending
        SetDirection = 1 << 5,   // CreateWithDrag direction phase
        MoveEntities = 1 << 6,   // Dragging selected objects
        SetAITarget = 1 << 7,    // Right-click order
        ZoomCamera = 1 << 8,     // Mousewheel zoom
        PanCamera = 1 << 9,      // Right-click drag pan
    } gm_cursor_mode = GMCursorMode::None;

    friend GMCursorMode operator|(GMCursorMode a, GMCursorMode b)
        { return GMCursorMode(unsigned(a) | unsigned(b)); }
    friend GMCursorMode& operator|=(GMCursorMode& a, GMCursorMode b)
        { return a = GMCursorMode(unsigned(a) | unsigned(b)); }
    friend GMCursorMode operator&(GMCursorMode a, GMCursorMode b)
        { return GMCursorMode(unsigned(a) & unsigned(b)); }

    bool has_cpu_ship = false;
    bool has_player_ship = false;
    bool has_teleporter = false;

    // GM waypoint placement/deletion state
    bool gm_add_waypoint_mode = false;
    bool gm_delete_waypoint_mode = false;
    int  gm_waypoint_set = 1;
    sp::ecs::Entity gm_waypoint_target_ship;
    int gm_drag_waypoint_id = -1;
    int gm_drag_waypoint_set = -1;
    sp::ecs::Entity gm_drag_waypoint_ship;

    // GM player-waypoint controls
    GuiElement* gm_player_waypoint_layout;
    GuiSelector* gm_waypoint_set_selector;
    GuiToggleButton* gm_show_waypoints_button;
    GuiToggleButton* gm_add_waypoint_button;
    GuiToggleButton* gm_route_toggle;
    GuiToggleButton* gm_delete_waypoint_button;

    bool show_health_bars = true;
    bool show_shield_segments = true;
    bool show_beam_arcs = true;
    bool show_ai_targets = true;

    GuiButton* create_button;
    GuiButton* cancel_action_button;

    GuiToggleButton* select_more_toggle;
    GuiToggleButton* select_stbo_toggle;
    GuiToggleButton* select_faction_toggle;

    std::function<void(glm::vec2)> pick_position_callback;
    std::function<void(sp::ecs::Entity)> pick_entity_callback;
    std::function<void(glm::vec2)> map_draw_add_callback;
    std::function<void()> map_draw_remove_last_callback;
    std::function<void()> map_draw_exit_callback;
    sp::io::Pointer::Button map_click_button = sp::io::Pointer::Button::Left;
    bool map_click_ctrl = false;
    bool pick_hid_tweak_dialog = false;

    void finishMapPick();
    sp::ecs::Entity findEntityAt(glm::vec2 position);

    GameMasterChatDialog* getChatDialog(sp::ecs::Entity entity);

    void set3DViewEnabled(bool enabled);

public:
    GameMasterScreen(RenderLayer* render_layer);
    virtual ~GameMasterScreen();

    virtual void update(float delta) override;

    void onMouseDown(sp::io::Pointer::Button button, glm::vec2 position);
    void onMouseDrag(glm::vec2 position);
    void onMouseUp(glm::vec2 position);
    void onMouseWheel(float value, glm::vec2 position);

    std::vector<sp::ecs::Entity> getSelection();
    void moveMapTo(glm::vec2 position, glm::vec2 screen_mod = glm::vec2{0.0f, 0.0f});
    void modifyZoomBy(float zoom);

    // Temporarily hide the tweak dialog and consume the next map click as a
    // position or an entity selection.
    void pickMapPosition(std::function<void(glm::vec2)> callback);
    void pickMapEntity(std::function<void(sp::ecs::Entity)> callback);
    void cancelMapPick();
    void beginMapDraw(std::function<void(glm::vec2)> add_point,
        std::function<void()> remove_last_point,
        std::function<void()> on_exit = nullptr);
    void cancelMapDraw();

    string getScriptExport(bool selected_only);
};
