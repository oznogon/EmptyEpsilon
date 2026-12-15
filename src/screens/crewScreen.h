#pragma once

#include <memory>
#include "engine.h"
#include "threatLevelEstimate.h"
#include "playerInfo.h"

#include "gui/gui2_canvas.h"

#include "ecs/entity.h"
#include "screenComponents/helpOverlay.h"
#include "screenComponents/viewport3d.h"
#include "screenComponents/viewportMainScreen.h"

class GuiButton;
class GuiHotkeyHelpOverlay;
class GuiPanel;
class GuiScrollContainer;
class GuiScrollFormattedText;
class GuiToggleButton;
class GuiViewportMainScreen;
class ImpulseSound;
class UtilityBeamSound;

class CrewScreen : public GuiCanvas, public Updatable
{
    P<ThreatLevelEstimate> threat_estimate;
public:
    explicit CrewScreen(RenderLayer* render_layer, bool with_3d_viewport);
    virtual void destroy() override;

    GuiContainer* getTabContainer();
    void addStationTab(GuiElement* element, CrewPosition position, string name, string icon);
    void finishCreation();

    void setDroneViewport(sp::ecs::Entity drone);
    void clearDroneViewport();

    virtual void update(float delta) override;

    virtual bool onPointerDown(sp::io::Pointer::Button button, glm::vec2 position, sp::io::Pointer::ID id) override;

private:
    GuiElement* main_panel;
    GuiViewportMainScreen* viewport{ nullptr };
    GuiButton* select_crew_screen_button;
    GuiScrollContainer* select_crew_screen_list;
    // If true, the split viewport follows the replicated main screen
    // camera controls and local split screen controls aren't shown.
    bool split_view_sync = true;
    GuiElement* split_view_controls{ nullptr };
    GuiToggleButton* split_view_open_button{ nullptr };
    GuiPanel* split_view_strip{ nullptr };
    GuiToggleButton* split_front_button{ nullptr };
    GuiToggleButton* split_back_button{ nullptr };
    GuiToggleButton* split_left_button{ nullptr };
    GuiToggleButton* split_right_button{ nullptr };
    GuiToggleButton* split_target_button{ nullptr };
    GuiPanel* button_strip;
    GuiHotkeyHelpOverlay* keyboard_help;
    GuiPanel* message_frame;
    GuiScrollFormattedText* message_text;
    GuiButton* message_close_button;
    std::unique_ptr<ImpulseSound> impulse_sound;
    std::unique_ptr<UtilityBeamSound> utility_beam_sound;

    struct CrewTabInfo {
        GuiToggleButton* button;
        GuiElement* element;
        CrewPosition position;
    };

    CrewPosition current_position = CrewPosition::helmsOfficer;
    std::vector<CrewTabInfo> tabs;
    void showNextTab(int offset = 1);
    void showTab(GuiElement* element);
    std::vector<string> hotkey_categories = {tr("hotkey_menu", "General"), tr("hotkey_menu", "Crew screens")};

    GuiElement* findTab(string name);

    void tileViewport();
    void syncSplitViewButtons();
    void closeSplitViewPopup();
    void rotateSplitView(bool left);
};
