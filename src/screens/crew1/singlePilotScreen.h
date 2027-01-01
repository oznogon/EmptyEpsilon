#pragma once

#include "gui/gui2_overlay.h"
#include "gui/joystickConfig.h"
#include "screenComponents/targetsContainer.h"
#include "multiplayer/weaponTargetSync.h"

class AimLock;
class AimLockButton;
class GuiCombatManeuver;
class GuiCombatManeuver;
class GuiCustomShipFunctions;
class GuiMissileTubeControls;
class GuiRadarView;
class GuiSelector;
class GuiToggleButton;
class GuiUtilityBeamControls;
class GuiUtilityBeamRotationDial;

class SinglePilotScreen : public GuiOverlay
{
private:
    GuiElement* warp_controls;
    GuiElement* jump_controls;
    GuiCombatManeuver* combat_maneuver;

    TargetsContainer targets;
    WeaponTargetSync weapon_target_sync;
    GuiRadarView* radar;
    AimLock* missile_aim;
    AimLockButton* lock_aim;
    GuiToggleButton* clear_target;
    GuiMissileTubeControls* tube_controls;
    GuiElement* beam_info_box;
    GuiSelector* sidebar_selector;
    GuiCustomShipFunctions* custom_function_sidebar;
    GuiUtilityBeamControls* utility_beam_sidebar;
    GuiUtilityBeamRotationDial* utility_beam_dial;
    bool drag_rotate;
    bool continuous_turning = false;
public:
    SinglePilotScreen(GuiContainer* owner);

    virtual void onDraw(sp::RenderTarget& target) override;
    virtual void onUpdate() override;
};
