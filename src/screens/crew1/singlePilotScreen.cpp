#include "singlePilotScreen.h"
#include "main.h"
#include <i18n.h>
#include "featureDefs.h"
#include "playerInfo.h"
#include "gameGlobalInfo.h"
#include "preferenceManager.h"

#include "components/customshipfunction.h"
#include "components/reactor.h"
#include "components/warpdrive.h"
#include "components/jumpdrive.h"
#include "components/collision.h"
#include "components/maneuveringthrusters.h"
#include "components/beamweapon.h"
#include "components/missiletubes.h"
#include "components/shields.h"
#include "components/target.h"
#include "components/beamWeaponTarget.h"
#include "components/missileWeaponTarget.h"
#include "components/radar.h"
#include "components/drone.h"
#include "components/utilityBeam.h"
#include "components/mounts.h"

#include "screenComponents/aimLock.h"
#include "screenComponents/alertOverlay.h"
#include "screenComponents/beamFrequencySelector.h"
#include "screenComponents/beamTargetSelector.h"
#include "screenComponents/combatManeuver.h"
#include "screenComponents/commsOverlay.h"
#include "screenComponents/customShipFunctions.h"
#include "screenComponents/dockingButton.h"
#include "screenComponents/impulseControls.h"
#include "screenComponents/infoDisplay.h"
#include "screenComponents/jumpControls.h"
#include "screenComponents/missileTubeControls.h"
#include "screenComponents/openCommsButton.h"
#include "screenComponents/powerDamageIndicator.h"
#include "screenComponents/radarView.h"
#include "screenComponents/shieldsEnableButton.h"
#include "screenComponents/utilityBeamControls.h"
#include "screenComponents/utilityBeamRotationDial.h"
#include "screenComponents/viewport3d.h"
#include "screenComponents/warpControls.h"

#include "gui/theme.h"
#include "gui/gui2_image.h"
#include "gui/gui2_keyvaluedisplay.h"
#include "gui/gui2_label.h"
#include "gui/gui2_selector.h"
#include "gui/gui2_togglebutton.h"

SinglePilotScreen::SinglePilotScreen(GuiContainer* owner)
: GuiOverlay(owner, "SINGLEPILOT_SCREEN", GuiTheme::getColor("background"))
{
    // Render the radar shadow and background decorations.
    (new GuiImage(this, "BACKGROUND_GRADIENT", ""))
        ->setTextureThemed("background.gradient_single")
        ->setPosition(glm::vec2(0.0f, 0.0f), sp::Alignment::Center)
        ->setSize(1200.0f, 900.0f);

    (new GuiOverlay(this, "BACKGROUND_CROSSES", glm::u8vec4{255, 255, 255, 255}))
        ->setTextureTiledThemed("background.crosses");

    // Render the alert level color overlay.
    new AlertLevelOverlay(this);

    // 5U tactical radar with piloting features.
    radar = new GuiRadarView(this, "TACTICAL_RADAR", &targets);
    radar
        ->setRangeIndicatorStepSize(1000.0f)
        ->shortRange()
        ->enableGhostDots()
        ->enableWaypoints()
        ->enableCallsigns()
        ->enableHeadingIndicators()
        ->setStyle(GuiRadarView::Circular)
        ->setCallbacks(
            // Mouse down
            [this](sp::io::Pointer::Button button, glm::vec2 position)
            {
                auto last_target = targets.get();
                targets.setToClosestTo(position, 250, TargetsContainer::Targetable);
                if (!targets.get()) targets.set(last_target);
                if (my_spaceship && targets.get() && (targets.get() != last_target))
                {
                    uint32_t sequence = weapon_target_sync.beginRequest(WeaponTargetSync::Beam | WeaponTargetSync::Missile);
                    my_player_info->commandSetCommsTarget(targets.get());
                    my_player_info->commandSetBeamTarget(targets.get(), sequence);
                    my_player_info->commandSetMissileTarget(targets.get(), sequence);
                    drag_rotate = false;
                }
                else if (auto transform = my_spaceship.getComponent<sp::Transform>())
                {
                    my_player_info->commandTargetRotation(vec2ToAngle(position - transform->getPosition()));
                    drag_rotate = true;
                }
            },
            // Mouse drag
            [this](glm::vec2 position)
            {
                // If we're dragging, rotate us toward the drag point.
                if (drag_rotate)
                {
                    if (auto transform = my_spaceship.getComponent<sp::Transform>())
                        my_player_info->commandTargetRotation(vec2ToAngle(position - transform->getPosition()));
                }
            },
            // Mouse up
            [this](glm::vec2 position)
            {
                drag_rotate = false;
            },
            // Mouse wheel
            nullptr
        )
        ->setAutoRotating(PreferencesManager::get("single_pilot_radar_lock", "0") == "1")
        ->setPosition(0.0f, 0.0f, sp::Alignment::Center)
        ->setSize(GuiElement::GuiSizeMatchHeight, 650.0f);

    // Ship stats and combat maneuver at bottom right corner of left panel.
    // TODO: Layout attributes
    combat_maneuver = new GuiCombatManeuver(this, "COMBAT_MANEUVER");
    combat_maneuver
        ->setPosition(-20.0f, -180.0f, sp::Alignment::BottomRight)
        ->setSize(200.0f, 150.0f)
        ->setVisible(my_spaceship && my_spaceship.hasComponent<CombatManeuveringThrusters>());

    auto stats = new GuiElement(this, "STATS");
    stats
        ->setPosition(-20.0f, -20.0f, sp::Alignment::BottomRight)
        ->setSize(240.0f, 160.0f)
        ->setAttribute("layout", "vertical");
    auto energy_display = new EnergyInfoDisplay(stats, "ENERGY_DISPLAY", 0.45f);
    energy_display
        ->setIcon("gui/icons/energy")
        ->setTextSize(20.0f)
        ->setSize(240.0f, 40.0f);
    auto heading_display = new HeadingInfoDisplay(stats, "HEADING_DISPLAY", 0.45f);
    heading_display->setSize(240.0f, 40.0f);
    auto velocity_display = new VelocityInfoDisplay(stats, "VELOCITY_DISPLAY", 0.45f);
    velocity_display->setSize(240.0f, 40.0f);
    auto shields_display = new ShieldsInfoDisplay(stats, "SHIELDS_DISPLAY", 0.45f);
    shields_display->setSize(240.0f, 40.0f);

    // Unlocked missile aim dial and lock controls.
    missile_aim = new AimLock(this, "MISSILE_AIM", radar, -90, 360 - 90, 0,
        [this](float value)
        {
            tube_controls->setMissileTargetAngle(value);
        }
    );
    missile_aim
        ->setPosition(0.0f, 0.0f, sp::Alignment::Center)
        ->setSize(GuiElement::GuiSizeMatchHeight, 700.0f);

    // Weapon tube controls.
    tube_controls = new GuiMissileTubeControls(this, "MISSILE_TUBES");
    tube_controls->setPosition(20.0f, -20.0f, sp::Alignment::BottomLeft);
    radar->enableTargetProjections(tube_controls);

    beam_info_box = new GuiElement(this, "BEAM_INFO_BOX");
    beam_info_box
        ->setPosition(0.0f, -20.0f, sp::Alignment::BottomCenter)
        ->setSize(500.0f, GuiElement::GuiSizeRow)
        ->hide();

    // Beam controls beneath the radar.
    if (gameGlobalInfo->use_beam_shield_frequencies || gameGlobalInfo->use_system_damage)
    {
        beam_info_box->show();
        (new GuiLabel(beam_info_box, "BEAM_INFO_LABEL", tr("beam_controls", "Beams")))
            ->addBackground()
            ->setPosition(0.0f, 0.0f, sp::Alignment::BottomLeft)
            ->setSize(80.0f, GuiElement::GuiSizeRow);
        (new GuiBeamFrequencySelector(beam_info_box, "BEAM_FREQUENCY_SELECTOR"))
            ->setPosition(80.0f, 0.0f, sp::Alignment::BottomLeft)
            ->setSize(132.0f, GuiElement::GuiSizeRow);
        (new GuiPowerDamageIndicator(beam_info_box, "", ShipSystem::Type::BeamWeapons, sp::Alignment::CenterLeft))
            ->setPosition(0.0f, 0.0f, sp::Alignment::BottomLeft)
            ->setSize(212.0f, GuiElement::GuiSizeRow);
        (new GuiBeamTargetSelector(beam_info_box, "BEAM_TARGET_SELECTOR"))
            ->setPosition(0.0f, 0.0f, sp::Alignment::BottomRight)
            ->setSize(288.0f, GuiElement::GuiSizeRow);
    }

    // Engine layout in top left corner of left panel.
    auto engine_layout = new GuiElement(this, "ENGINE_LAYOUT");
    engine_layout
        ->setPosition(20.0f, 110.0f, sp::Alignment::TopLeft)
        ->setSize(GuiElement::GuiSizeMax, 250.0f)
        ->setAttribute("layout", "horizontal");
    (new GuiImpulseControls(engine_layout, "IMPULSE"))
        ->setSize(100.0f, GuiElement::GuiSizeMax);
    warp_controls = (new GuiWarpControls(engine_layout, "WARP"))
        ->setSize(100.0f, GuiElement::GuiSizeMax);
    jump_controls = (new GuiJumpControls(engine_layout, "JUMP"))
        ->setSize(100.0f, GuiElement::GuiSizeMax);

    // Docking, comms, and shields buttons across top.
    // Docking, comms, and shields buttons across top.
    (new GuiDockingButton(this, "DOCKING"))
        ->setPosition(20.0f, 20.0f, sp::Alignment::TopLeft)
        ->setSize(250.0f, GuiElement::GuiSizeRow);
    (new GuiOpenCommsButton(this, "OPEN_COMMS_BUTTON", tr("comms_controls", "Open comms"), &targets))
        ->setPosition(270.0f, 20.0f, sp::Alignment::TopLeft)
        ->setSize(250.0f, GuiElement::GuiSizeRow);
    (new GuiCommsOverlay(this))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    (new GuiShieldsEnableButton(this, "SHIELDS_ENABLE"))
        ->setPosition(520.0f, 20.0f, sp::Alignment::TopLeft)
        ->setSize(250.0f, GuiElement::GuiSizeRow);

    // Button to clear the currently selected target.
    clear_target = new GuiToggleButton(this, "CLEAR_TARGET", tr("clear-target", "Clear"),
        [this](bool value)
        {
            targets.clear();
            uint32_t sequence = weapon_target_sync.beginRequest(WeaponTargetSync::All);
            my_player_info->commandSetTarget(sp::ecs::Entity(), sequence);
        }
    );
    clear_target
        ->setIcon("gui/icons/lock")
        ->setPosition(30.0f, 70.0f, sp::Alignment::TopCenter)
        ->setSize(110.0f, GuiElement::GuiSizeRow);

    // Missile lock button near top right of left panel.
    lock_aim = new AimLockButton(this, "LOCK_AIM", tube_controls, missile_aim);
    lock_aim
        ->setPosition(140.0f, 70.0f, sp::Alignment::TopCenter)
        ->setSize(110.0f, GuiElement::GuiSizeRow);

    auto mounts_comp = my_spaceship.getComponent<Mounts>();
    const Mount* ub_mount = nullptr;
    if (mounts_comp)
    {
        for (auto& m : mounts_comp->mounts)
        {
            if (m.type == MountType::UtilityBeam)
            {
                ub_mount = &m;
                break;
            }
        }
    }

    sidebar_selector = new GuiSelector(this, "SINGLEPILOT_SIDEBAR_SELECTOR",
        [this](int index, string value)
        {
            if (value == "func")
            {
                custom_function_sidebar->setVisible(custom_function_sidebar->hasEntries());
                utility_beam_sidebar->hide();
                utility_beam_dial->hide();
            }
            else if (value == "util")
            {
                custom_function_sidebar->hide();
                utility_beam_sidebar->show();
                utility_beam_dial->show();
            }
        }
    );
    sidebar_selector
        ->setPosition(-20.0f, 120.0f, sp::Alignment::TopRight)
        ->setSize(250.0f, GuiElement::GuiSizeRow)
        ->hide();

    custom_function_sidebar = new GuiCustomShipFunctions(this, CrewPosition::singlePilot, "SINGLEPILOT_CUSTOM_FUNCS");
    custom_function_sidebar
        ->setPosition(-20.0f, 170.0f, sp::Alignment::TopRight)
        ->setSize(250.0f, 300.0f)
        ->hide();

    utility_beam_sidebar = new GuiUtilityBeamControls(this, CrewPosition::singlePilot, "UTILITY_BEAM_CONTROLS");
    utility_beam_sidebar
        ->setPosition(-20.0f, 170.0f, sp::Alignment::TopRight)
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->hide()
        ->setAttribute("layout", "vertical");

    utility_beam_dial = new GuiUtilityBeamRotationDial(radar, "UTILITY_BEAM_DIAL", radar);
    utility_beam_dial
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->hide();

    if (custom_function_sidebar->hasEntries())
    {
        sidebar_selector->addEntry(tr("sidebar_tab", "Functions"), "func");
        sidebar_selector->show();
    }
    if (ub_mount && ub_mount->crew_positions.has(CrewPosition::singlePilot))
    {
        sidebar_selector->addEntry(tr("sidebar_tab", "Utility beam"), "util");
        sidebar_selector->show();
    }

    // Set initial sidebar state by manually applying the first tab.
    if (sidebar_selector->entryCount() > 0)
    {
        sidebar_selector->setSelectionIndex(0);
        if (sidebar_selector->getSelectionValue() == "func")
            custom_function_sidebar->setVisible(custom_function_sidebar->hasEntries());
        else if (sidebar_selector->getSelectionValue() == "util")
        {
            utility_beam_sidebar->show();
            utility_beam_dial->show();
        }
    }
}

void SinglePilotScreen::onDraw(sp::RenderTarget& renderer)
{
    if (my_spaceship)
    {
        warp_controls->setVisible(my_spaceship.hasComponent<WarpDrive>());
        jump_controls->setVisible(my_spaceship.hasComponent<JumpDrive>());
        beam_info_box->setVisible(my_spaceship.hasComponent<BeamWeaponSys>() && (gameGlobalInfo->use_beam_shield_frequencies || gameGlobalInfo->use_system_damage));

        const bool has_tubes = my_spaceship.hasComponent<MissileTubes>();
        lock_aim->setVisible(has_tubes);
        if (utility_beam_dial->isVisible())
            missile_aim->hide();
        else
            missile_aim->setVisible(has_tubes && tube_controls->getManualAim());

    }
    GuiOverlay::onDraw(renderer);
}

void SinglePilotScreen::onUpdate()
{
    if (!my_spaceship || !isVisible()) return;

    sp::ecs::Entity authoritative_target;
    if (weapon_target_sync.update(WeaponTargetSync::Priority::GenericThenBeamThenMissile, targets.get(), authoritative_target))
        targets.set(authoritative_target);

    auto set_weapon_target = [this](sp::ecs::Entity target)
    {
        uint32_t sequence = weapon_target_sync.beginRequest(WeaponTargetSync::Beam | WeaponTargetSync::Missile);
        my_player_info->commandSetCommsTarget(target);
        my_player_info->commandSetBeamTarget(target, sequence);
        my_player_info->commandSetMissileTarget(target, sequence);
    };

    // Copied and pasted from Helms screen.
    auto thrusters = my_spaceship.getComponent<ManeuveringThrusters>();
    float turn_scale = thrusters ? thrusters->speed : 10.0f;
    auto continuous_angle = (keys.helms_turn_right.getContinuousValue() - keys.helms_turn_left.getContinuousValue()) * turn_scale;
    continuous_angle += (keys.helms_turn_right.getAxis0Value() - keys.helms_turn_left.getAxis0Value()) * turn_scale;
    continuous_angle += (keys.helms_turn_right.getAxis1Value() - keys.helms_turn_left.getAxis1Value()) * turn_scale;
    float discrete_angle = 0.0f;
    if (keys.helms_turn_right.isDiscreteStepDown() || keys.helms_turn_right.isRepeatReady()) discrete_angle += 5.0f;
    if (keys.helms_turn_left.isRepeatReady()) discrete_angle -= 5.0f;
    if (continuous_angle != 0.0f)
    {
        if (auto transform = my_spaceship.getComponent<sp::Transform>())
            my_player_info->commandTargetRotation(transform->getRotation() + continuous_angle + discrete_angle);
        continuous_turning = true;
    }
    else if (discrete_angle != 0.0f)
    {
        if (auto transform = my_spaceship.getComponent<sp::Transform>())
            my_player_info->commandTargetRotation(transform->getRotation() + discrete_angle);
        continuous_turning = false;
    }
    else if (continuous_turning)
    {
        my_player_info->commandTurnSpeed(0.0f);
        continuous_turning = false;
    }

    // Copied and pasted from Weapons screen.
    // Target selection cycle keybinds.
    // Select hostile targets.
    if (keys.weapons_enemy_next_target.getDown())
    {
        if (auto transform = my_spaceship.getComponent<sp::Transform>())
        {
            auto lrr = my_spaceship.getComponent<LongRangeRadar>();
            float radar_range = lrr ? lrr->short_range : 5000.0f;
            if (auto sensors = my_spaceship.getComponent<SensorsSystem>())
                radar_range = sensorsScaleShortRange(radar_range, sensors->getSystemEffectiveness());
            targets.setNextTarget(
                transform->getPosition(),
                radar_range,
                TargetsContainer::ESelectionType::Targetable,
                TargetsContainer::KnownFriendOrFoe::KnownHostile
            );
            set_weapon_target(targets.get());
        }
    }
    if (keys.weapons_enemy_prev_target.getDown())
    {
        if (auto transform = my_spaceship.getComponent<sp::Transform>())
        {
            auto lrr = my_spaceship.getComponent<LongRangeRadar>();
            float radar_range = lrr ? lrr->short_range : 5000.0f;
            if (auto sensors = my_spaceship.getComponent<SensorsSystem>())
                radar_range = sensorsScaleShortRange(radar_range, sensors->getSystemEffectiveness());
            targets.setPrevTarget(
                transform->getPosition(),
                radar_range,
                TargetsContainer::ESelectionType::Targetable,
                TargetsContainer::KnownFriendOrFoe::KnownHostile
            );
            set_weapon_target(targets.get());
        }
    }

    // Select any non-friendly target.
    if (keys.weapons_next_target.getDown())
    {
        if (auto transform = my_spaceship.getComponent<sp::Transform>())
        {
            auto lrr = my_spaceship.getComponent<LongRangeRadar>();
            float radar_range = lrr ? lrr->short_range : 5000.0f;
            if (auto sensors = my_spaceship.getComponent<SensorsSystem>())
                radar_range = sensorsScaleShortRange(radar_range, sensors->getSystemEffectiveness());
            targets.setNextTarget(
                transform->getPosition(),
                radar_range,
                TargetsContainer::ESelectionType::Targetable,
                TargetsContainer::KnownFriendOrFoe::NotKnownFriendly
            );
            set_weapon_target(targets.get());
        }
    }
    if (keys.weapons_prev_target.getDown())
    {
        if (auto transform = my_spaceship.getComponent<sp::Transform>())
        {
            auto lrr = my_spaceship.getComponent<LongRangeRadar>();
            float radar_range = lrr ? lrr->short_range : 5000.0f;
            if (auto sensors = my_spaceship.getComponent<SensorsSystem>())
                radar_range = sensorsScaleShortRange(radar_range, sensors->getSystemEffectiveness());
            targets.setPrevTarget(
                transform->getPosition(),
                radar_range,
                TargetsContainer::ESelectionType::Targetable,
                TargetsContainer::KnownFriendOrFoe::NotKnownFriendly
            );
            set_weapon_target(targets.get());
        }
    }
    // Clear selected target.
    if (keys.weapons_clear_target.getDown())
    {
        targets.clear();
        uint32_t sequence = weapon_target_sync.beginRequest(WeaponTargetSync::All);
        my_player_info->commandSetTarget(sp::ecs::Entity(), sequence);
    }

    auto mounts_comp = my_spaceship.getComponent<Mounts>();
    const Mount* ub_mount = nullptr;
    if (mounts_comp) {
        for (auto& m : mounts_comp->mounts) {
            if (m.type == MountType::UtilityBeam) { ub_mount = &m; break; }
        }
    }

    // Synchronize the Functions sidebar tab with current custom ship functions.
    bool should_have_func_tab = custom_function_sidebar->hasEntries();
    bool has_func_tab = sidebar_selector->indexByValue("func") != -1;
    if (should_have_func_tab && !has_func_tab)
    {
        sidebar_selector->addEntry(tr("sidebar_tab", "Functions"), "func");
        sidebar_selector->show();
        if (sidebar_selector->getSelectionIndex() == -1)
        {
            int func_idx = sidebar_selector->indexByValue("func");
            if (func_idx != -1)
            {
                sidebar_selector->setSelectionIndex(func_idx);
                custom_function_sidebar->show();
            }
        }
    }
    else if (!should_have_func_tab && has_func_tab)
    {
        bool func_was_selected = sidebar_selector->getSelectionValue() == "func";
        sidebar_selector->removeEntry(sidebar_selector->indexByValue("func"));
        custom_function_sidebar->hide();
        if (func_was_selected)
        {
            int util_idx = sidebar_selector->indexByValue("util");
            if (util_idx != -1)
            {
                sidebar_selector->setSelectionIndex(util_idx);
                utility_beam_sidebar->show();
                utility_beam_dial->show();
            }
            else
            {
                sidebar_selector->setSelectionIndex(-1);
                sidebar_selector->hide();
            }
        }
        if (sidebar_selector->entryCount() == 0) sidebar_selector->hide();
    }

    // Synchronize the Utility Beam sidebar tab with the current crew_positions mask.
    bool should_have_util_tab = ub_mount && ub_mount->crew_positions.has(CrewPosition::singlePilot);
    bool has_util_tab = sidebar_selector->indexByValue("util") != -1;
    if (should_have_util_tab && !has_util_tab)
    {
        sidebar_selector->addEntry(tr("sidebar_tab", "Utility beam"), "util");
        sidebar_selector->show();
        if (sidebar_selector->getSelectionIndex() == -1)
        {
            int util_idx = sidebar_selector->indexByValue("util");
            if (util_idx != -1)
            {
                sidebar_selector->setSelectionIndex(util_idx);
                utility_beam_sidebar->show();
                utility_beam_dial->show();
            }
        }
    }
    else if (!should_have_util_tab && has_util_tab)
    {
        bool util_was_selected = sidebar_selector->getSelectionValue() == "util";
        sidebar_selector->removeEntry(sidebar_selector->indexByValue("util"));
        utility_beam_sidebar->hide();
        utility_beam_dial->hide();

        if (util_was_selected)
        {
            int func_idx = sidebar_selector->indexByValue("func");
            if (func_idx != -1)
            {
                sidebar_selector->setSelectionIndex(func_idx);
                custom_function_sidebar->setVisible(custom_function_sidebar->hasEntries());
            }
            else
            {
                sidebar_selector->setSelectionIndex(-1);
                sidebar_selector->hide();
            }
        }
        if (sidebar_selector->entryCount() == 0) sidebar_selector->hide();
    }

    // Manual missile aiming keybinds.
    auto aim_adjust = (
        keys.weapons_aim_left.getContinuousValue()
        + keys.weapons_aim_left.getAxis0Value()
        + keys.weapons_aim_left.getAxis1Value()
    ) - (
        keys.weapons_aim_right.getContinuousValue()
        + keys.weapons_aim_right.getAxis0Value()
        + keys.weapons_aim_right.getAxis1Value()
    );
    if (aim_adjust != 0.0f)
    {
        missile_aim->setValue(missile_aim->getValue() - 5.0f * aim_adjust);
        tube_controls->setMissileTargetAngle(missile_aim->getValue());
    }
    if (keys.weapons_aim_left.isDiscreteStepDown() || keys.weapons_aim_left.isRepeatReady())
    {
        missile_aim->setValue(missile_aim->getValue() - 5.0f);
        tube_controls->setMissileTargetAngle(missile_aim->getValue());
    }
    if (keys.weapons_aim_right.isDiscreteStepDown() || keys.weapons_aim_right.isRepeatReady())
    {
        missile_aim->setValue(missile_aim->getValue() + 5.0f);
        tube_controls->setMissileTargetAngle(missile_aim->getValue());
    }

    // Light up clear target button if a target is selected.
    const bool has_target = targets.getTargets().size() > 0;
    clear_target
        ->setValue(has_target)
        ->setEnable(has_target);
}
