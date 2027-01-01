#include "missileWeaponsScreen.h"
#include <i18n.h>
#include "playerInfo.h"
#include "gameGlobalInfo.h"
#include "preferenceManager.h"
#include "crewPositionRequirements.h"

#include "components/beamweapon.h"
#include "components/collision.h"
#include "components/drone.h"
#include "components/missiletubes.h"
#include "components/missileWeaponTarget.h"
#include "components/radar.h"
#include "components/reactor.h"
#include "components/shields.h"
#include "components/target.h"
#include "components/utilityBeam.h"
#include "components/mounts.h"

#include "screenComponents/aimLock.h"
#include "screenComponents/alertOverlay.h"
#include "screenComponents/customShipFunctions.h"
#include "screenComponents/missileTubeControls.h"
#include "screenComponents/powerDamageIndicator.h"
#include "screenComponents/radarView.h"
#include "screenComponents/utilityBeamControls.h"
#include "screenComponents/utilityBeamRotationDial.h"

#include "gui/theme.h"
#include "gui/gui2_image.h"
#include "gui/gui2_keyvaluedisplay.h"
#include "gui/gui2_label.h"
#include "gui/gui2_selector.h"

MissileWeaponsScreen::MissileWeaponsScreen(GuiContainer* owner)
: GuiOverlay(owner, "MISSILE_WEAPONS_SCREEN", GuiTheme::getColor("background"))
{
    // Draw background decorations.
    background_gradient = new GuiImage(this, "BACKGROUND_GRADIENT", "");
    background_gradient
        ->setTextureThemed("background.gradient")
        ->setPosition(0.0f, 0.0f, sp::Alignment::Center)
        ->setSize(1200.0f, 900.0f);

    background_crosses = new GuiOverlay(this, "BACKGROUND_CROSSES", glm::u8vec4{255, 255, 255, 255});
    background_crosses->setTextureTiledThemed("background.crosses");

    (new AlertLevelOverlay(this));

    // Message if entity lacks the MissileTubes component or mounts.
    no_weapons_label = new GuiLabel(this, "NO_WEAPONS_LABEL", crewPositionRequirements::getMissingMessage(CrewPosition::missileWeaponsOfficer), GuiElement::GuiSizeRow);
    no_weapons_label
        ->setAlignment(sp::Alignment::Center)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->hide();

    missile_controls = new GuiElement(this, "");
    missile_controls
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    radar = new GuiRadarView(missile_controls, "MISSILE_WEAPONS_RADAR", &targets);
    radar
        ->setAutoRotating(PreferencesManager::get("weapons_radar_lock", "0") == "1")
        ->setRangeIndicatorStepSize(1000.0f)
        ->shortRange()
        ->enableCallsigns()
        ->enableHeadingIndicators()
        ->setStyle(GuiRadarView::Circular)
        ->setCallbacks(
            [this](sp::io::Pointer::Button button, glm::vec2 position)
            {
                if (!my_spaceship) return;

                targets.setToClosestTo(position, 250.0f, TargetsContainer::Targetable);
                uint32_t sequence = weapon_target_sync.beginRequest(WeaponTargetSync::Missile);
                my_player_info->commandSetMissileTarget(targets.get(), sequence);
            }, nullptr, nullptr, nullptr
        )
        ->setPosition(0.0f, 0.0f, sp::Alignment::Center)
        ->setSize(GuiElement::GuiSizeMatchHeight, 800.0f);

    missile_aim = new AimLock(missile_controls, "MISSILE_AIM", radar, -90.0f, 360.0f - 90.0f, 0.0f,
        [this](float value)
        {
            tube_controls->setMissileTargetAngle(value);
        }
    );
    missile_aim
        ->setPosition(0.0f, 0.0f, sp::Alignment::Center)
        ->setSize(GuiElement::GuiSizeMatchHeight, 850.0f);

    tube_controls = new GuiMissileTubeControls(missile_controls, "MISSILE_TUBES");
    tube_controls->setPosition(20.0f, -20.0f, sp::Alignment::BottomLeft);
    radar->enableTargetProjections(tube_controls);

    lock_aim = new AimLockButton(missile_controls, "LOCK_AIM", tube_controls, missile_aim);
    lock_aim
        ->setPosition(250.0f, 20.0f, sp::Alignment::TopCenter)
        ->setSize(150.0f, GuiElement::GuiSizeRow);

    auto stats = new GuiElement(missile_controls, "WEAPONS_STATS");
    stats
        ->setPosition(20.0f, 100.0f, sp::Alignment::TopLeft)
        ->setSize(240.0f, 120.0f)
        ->setAttribute("layout", "vertical");

    energy_display = new GuiKeyValueDisplay(stats, "ENERGY_DISPLAY", 0.45f, tr("Energy"), "");
    energy_display
        ->setIcon("gui/icons/energy")
        ->setTextSize(20.0f)
        ->setSize(GuiElement::GuiSizeMax, 40.0f);
    front_shield_display = new GuiKeyValueDisplay(stats, "FRONT_SHIELD_DISPLAY", 0.45f, tr("shields","Front"), "");
    front_shield_display
        ->setIcon("gui/icons/shields-fore")
        ->setTextSize(20.0f)
        ->setSize(240.0f, 40.0f);
    rear_shield_display = new GuiKeyValueDisplay(stats, "REAR_SHIELD_DISPLAY", 0.45f, tr("shields", "Rear"), "");
    rear_shield_display
        ->setIcon("gui/icons/shields-aft")
        ->setTextSize(20.0f)
        ->setSize(240.0f, 40.0f);

    auto mounts_comp = my_spaceship.getComponent<Mounts>();
    const Mount* ub_mount = nullptr;
    if (mounts_comp) {
        for (auto& m : mounts_comp->mounts) {
            if (m.type == MountType::UtilityBeam) { ub_mount = &m; break; }
        }
    }

    sidebar_selector = new GuiSelector(this, "MISSILE_WEAPONS_SIDEBAR_SELECTOR",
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

    custom_function_sidebar = new GuiCustomShipFunctions(this, CrewPosition::missileWeaponsOfficer, "MISSILE_WEAPONS_CUSTOM_FUNCS");
    custom_function_sidebar
        ->setPosition(-20.0f, 170.0f, sp::Alignment::TopRight)
        ->setSize(250.0f, 450.0f)
        ->hide();

    utility_beam_sidebar = new GuiUtilityBeamControls(this, CrewPosition::weaponsOfficer, "UTILITY_BEAM_CONTROLS");
    utility_beam_sidebar
        ->setPosition(-20.0f, 170.0f, sp::Alignment::TopRight)
        ->setSize(250.0f, 500.0f)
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

    if (ub_mount && ub_mount->crew_positions.has(CrewPosition::weaponsOfficer))
    {
        sidebar_selector->addEntry(tr("sidebar_tab", "Utility beam"), "util");
        sidebar_selector->show();
    }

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

void MissileWeaponsScreen::onDraw(sp::RenderTarget& renderer)
{
    if (my_spaceship)
    {
        const bool has_tubes = crewPositionRequirements::hasRequirements(CrewPosition::missileWeaponsOfficer, my_spaceship);

        // If this ship has no tubes, notify the player.
        background_gradient->setVisible(has_tubes);
        missile_controls->setVisible(has_tubes);
        no_weapons_label->setVisible(!has_tubes);
        if (!has_tubes)
        {
            GuiOverlay::onDraw(renderer);
            return;
        }

        auto reactor = my_spaceship.getComponent<Reactor>();
        energy_display->setVisible(reactor);
        if (reactor)
            energy_display->setValue(string(static_cast<int>(reactor->energy)));

        auto shields = my_spaceship.getComponent<Shields>();
        if (shields && shields->entries.size() > 0)
        {
            front_shield_display
                ->setValue(string(shields->entries[0].percentage()) + "%")
                ->show();
        }
        else front_shield_display->hide();

        if (shields && shields->entries.size() > 1)
        {
            rear_shield_display
                ->setValue(string(shields->entries[1].percentage()) + "%")
                ->show();
        }
        else rear_shield_display->hide();

        lock_aim->setVisible(true);
        missile_aim->setVisible(tube_controls->getManualAim());
    }

    GuiOverlay::onDraw(renderer);
}

void MissileWeaponsScreen::onUpdate()
{
    if (!my_spaceship || !isVisible()) return;

    sp::ecs::Entity authoritative_target;
    if (weapon_target_sync.update(WeaponTargetSync::Priority::MissileThenGeneric, targets.get(), authoritative_target))
        targets.set(authoritative_target);

    auto setMissileTarget = [this](sp::ecs::Entity target)
    {
        uint32_t sequence = weapon_target_sync.beginRequest(WeaponTargetSync::Missile);
        my_player_info->commandSetMissileTarget(target, sequence);
    };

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
            setMissileTarget(targets.get());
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
            setMissileTarget(targets.get());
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
            setMissileTarget(targets.get());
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
            setMissileTarget(targets.get());
        }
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

        if (sidebar_selector->entryCount() == 0)
            sidebar_selector->hide();
    }

    // Synchronize the Utility Beam sidebar tab with the current crew_positions mask.
    bool should_have_util_tab = ub_mount && ub_mount->crew_positions.has(CrewPosition::weaponsOfficer);
    bool has_util_tab = sidebar_selector->indexByValue("util") != -1;
    if (should_have_util_tab && !has_util_tab)
    {
        sidebar_selector->addEntry(tr("weaponsTab", "Utility beam"), "util");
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

        if (sidebar_selector->entryCount() == 0)
            sidebar_selector->hide();
    }

    // Manual missile aiming keybinds.
    auto aim_adjust = (keys.weapons_aim_left.getContinuousValue() + keys.weapons_aim_left.getAxis0Value() + keys.weapons_aim_left.getAxis1Value())
        - (keys.weapons_aim_right.getContinuousValue() + keys.weapons_aim_right.getAxis0Value() + keys.weapons_aim_right.getAxis1Value());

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
}
