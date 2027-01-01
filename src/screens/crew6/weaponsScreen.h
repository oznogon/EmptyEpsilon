#pragma once

#include "gui/gui2_overlay.h"
#include "gui/joystickConfig.h"
#include "screenComponents/targetsContainer.h"
#include "multiplayer/weaponTargetSync.h"

class AimLock;
class AimLockButton;
class GuiImage;
class GuiKeyValueDisplay;
class GuiLabel;
class GuiMissileTubeControls;
class GuiRadarView;
class GuiToggleButton;
class GuiSelector;
class GuiCustomShipFunctions;
class GuiUtilityBeamControls;
class GuiUtilityBeamRotationDial;

class WeaponsScreen : public GuiOverlay
{
private:
    GuiImage* background_gradient;
    GuiElement* weapons_controls;
    GuiLabel* no_weapons_label;
    TargetsContainer targets;
    WeaponTargetSync weapon_target_sync;
    GuiKeyValueDisplay* energy_display;
    GuiKeyValueDisplay* front_shield_display;
    GuiKeyValueDisplay* rear_shield_display;
    GuiRadarView* radar;
    GuiMissileTubeControls* tube_controls;
    AimLock* missile_aim;
    AimLockButton* lock_aim;
    GuiElement* beam_info_box;
    GuiToggleButton* beam_safety;
    GuiSelector* sidebar_selector;
    GuiCustomShipFunctions* custom_function_sidebar;
    GuiUtilityBeamControls* utility_beam_sidebar;
    GuiUtilityBeamRotationDial* utility_beam_dial;
public:
    WeaponsScreen(GuiContainer* owner);

    virtual void onDraw(sp::RenderTarget& target) override;
    virtual void onUpdate() override;
};
