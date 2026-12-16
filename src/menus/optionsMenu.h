#pragma once

#include "gui/gui2_canvas.h"
#include "Updatable.h"

class GuiBasicSlider;
class GuiSlider;
class GuiToggleButton;
class GuiLabel;
class GuiSelector;

class OptionsMenu : public GuiCanvas, public Updatable
{
public:
    enum class ReturnTo
    {
        Main,
        ShipSelection,
        None
    };
private:
    GuiSelector* options_selector;
    GuiElement* graphics_page;
    GuiElement* audio_page;
    GuiElement* interface_page;
    GuiElement* autoconnect_page;

    GuiToggleButton* helms_radar_lock_toggle;
    GuiToggleButton* weapons_radar_lock_toggle;
    GuiToggleButton* science_radar_lock_toggle;
    GuiBasicSlider* camera_sensitivity_slider;
    GuiLabel* camera_sensitivity_overlay_label;
    GuiToggleButton* split_view_sync_toggle;
    GuiSlider* sound_volume_slider;
    GuiSlider* music_volume_slider;
    GuiSlider* impulse_volume_slider;
    GuiLabel* sound_volume_overlay_label;
    GuiLabel* music_volume_overlay_label;

    GuiToggleButton* fullscreen_toggle;
    GuiBasicSlider* graphics_fov_slider{};
    GuiLabel* graphics_fov_overlay_label{};
    GuiBasicSlider* graphics_draw_distance_slider{};
    GuiLabel* graphics_draw_distance_overlay_label{};

    std::vector<string> hotkey_categories;
    GuiLabel* impulse_volume_overlay_label;
    OptionsMenu::ReturnTo return_to;

    void setupInterfaceOptions(OptionsMenu::ReturnTo return_to);
    void setupGraphicsOptions();
    void setupAudioOptions();
    void setupAutoconnectOptions();
    void setTabOptions();
public:
    OptionsMenu(ReturnTo return_to=ReturnTo::Main);

    virtual void update(float delta) override;
};
