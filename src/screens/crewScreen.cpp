#include "crewScreen.h"
#include <i18n.h>
#include "epsilonServer.h"
#include "main.h"
#include "gameGlobalInfo.h"
#include "preferenceManager.h"
#include "playerInfo.h"
#include "multiplayer_client.h"
#include "soundManager.h"

#include "components/customshipfunction.h"

#include "screenComponents/helpOverlay.h"
#include "screenComponents/impulseSound.h"
#include "screenComponents/indicatorOverlays.h"
#include "screenComponents/noiseOverlay.h"
#include "screenComponents/shipDestroyedPopup.h"
#include "screenComponents/utilityBeamSound.h"
#include "screenComponents/viewportMainScreen.h"

#include "gui/gui2_panel.h"
#include "gui/gui2_scrollcontainer.h"
#include "gui/gui2_scrolltextcontainer.h"
#include "gui/gui2_togglebutton.h"
#include "gui/joystickConfig.h"

CrewScreen::CrewScreen(RenderLayer* render_layer, bool with_3d_viewport)
: GuiCanvas(render_layer)
{
    if (with_3d_viewport)
    {
        // The split camera view follows the replicated main screen setting
        // unless the split_view_sync preference is set to "0",
        // in which case it has its own local-only controls independent of
        // the main screen controls.
        split_view_sync = PreferencesManager::get("split_view_sync", "1") != "0";
        auto split_sync_state = split_view_sync
            ? GuiViewportMainScreen::SyncState::Synchronized
            : GuiViewportMainScreen::SyncState::NotSynchronized;

        // Create a 3D viewport behind everything, to serve as the split camera view.
        viewport = new GuiViewportMainScreen(this, "3D_VIEW", split_sync_state);
        viewport
            ->showCallsigns()
            ->showHeadings()
            ->showSpacedust()
            ->setPosition(1200.0f, 0.0f, sp::Alignment::TopLeft)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
            ->hide();

        // Local controls for the split camera view, shown only if they aren't
        // being synchronized with the main screen.
        if (!split_view_sync)
        {
            split_view_controls = new GuiElement(this, "SPLIT_VIEW_CONTROLS");
            split_view_controls
                ->setPosition(-20.0f, 20.0f, sp::Alignment::TopRight)
                ->setSize(250.0f, GuiElement::GuiSizeMax);

            split_view_strip = new GuiPanel(split_view_controls, "SPLIT_VIEW_CONTROLS_STRIP");
            split_view_strip
                ->setSize(GuiElement::GuiSizeMax, 0.0f)
                ->hide()
                ->setAttribute("layout", "vertical");

            split_view_open_button = new GuiToggleButton(split_view_controls, "SPLIT_VIEW_CONTROLS_SHOW", tr("mainscreen", "Camera controls"),
                [this](bool value)
                {
                    if (value) syncSplitViewButtons();
                    split_view_strip
                        ->setVisible(value)
                        ->moveToFront();
                }
            );
            split_view_open_button->setValue(false)->setSize(GuiElement::GuiSizeMax, 50.0f);

            // Same UI pattern as main screen controls, without radar/comms options.
            auto makeFacingButton = [this](string text, GuiViewportMainScreen::CameraFacing facing)
            {
                return new GuiToggleButton(split_view_strip, "", text,
                    [this, facing](bool)
                    {
                        if (viewport) viewport->setCameraFacing(facing);
                        closeSplitViewPopup();
                    }
                );
            };
            split_front_button = makeFacingButton(
                tr("mainscreen", "Front"),
                GuiViewportMainScreen::CameraFacing::Front
            );
            split_back_button = makeFacingButton(
                tr("mainscreen", "Back"),
                GuiViewportMainScreen::CameraFacing::Back
            );
            split_left_button = makeFacingButton(
                tr("mainscreen", "Left"),
                GuiViewportMainScreen::CameraFacing::Left
            );
            split_right_button = makeFacingButton(
                tr("mainscreen", "Right"),
                GuiViewportMainScreen::CameraFacing::Right
            );
            split_target_button = makeFacingButton(
                tr("mainscreen", "Target lock"),
                GuiViewportMainScreen::CameraFacing::Target
            );

            split_view_strip->setSize(GuiElement::GuiSizeMax, 250.0f);
            for (auto* button : {split_front_button, split_back_button, split_left_button, split_right_button, split_target_button})
                button->setSize(GuiElement::GuiSizeMax, 50.0f);

            split_view_controls->hide();
        }
    }

    main_panel = new GuiElement(this, "MAIN");
    main_panel->setSize(1200.0f, GuiElement::GuiSizeMax);

    select_crew_screen_button = new GuiButton(main_panel, "", "",
        [this]()
        {
            select_crew_screen_list->show();
        }
    );
    select_crew_screen_button
        ->setPosition(-20.0f, 20.0f, sp::Alignment::TopRight)
        ->setSize(250.0f, GuiElement::GuiSizeRow);

    select_crew_screen_list = new GuiScrollContainer(main_panel, "");
    select_crew_screen_list
        ->setPosition(-20.0f, 20.0f, sp::Alignment::TopRight)
        ->setSize(280.0f, GuiElement::GuiSizeMax)
        ->hide();

    button_strip = new GuiPanel(select_crew_screen_list, "");
    button_strip
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopRight)
        ->setSize(250.0f, GuiElement::GuiSizeRow);

    message_frame = new GuiPanel(main_panel, "");
    message_frame
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopCenter)
        ->setSize(900.0f, 230.0f)
        ->hide();

    message_text = new GuiScrollFormattedText(message_frame, "", "");
    message_text
        ->setTextSize(20.0f)
        ->setPosition(20.0f, 20.0f, sp::Alignment::TopLeft)
        ->setSize(860.0f /* 900 - 40 */, 160.0f /* 200 - 40 */);

    message_close_button = new GuiButton(message_frame, "", tr("button", "Close"),
        [this]()
        {
            if (auto csf = my_spaceship.getComponent<CustomShipFunctions>())
            {
                for (auto& f : csf->functions)
                {
                    if (f.crew_positions.has(current_position) && f.type == CustomShipFunctions::Function::Type::Message)
                    {
                        my_player_info->commandCustomFunction(f.name);
                        break;
                    }
                }
            }
        }
    );
    message_close_button
        ->setTextSize(30.0f)
        ->setPosition(-20.0f, -20.0f, sp::Alignment::BottomRight)
        ->setSize(300.0f, 30.0f);

    if (PreferencesManager::get("voice_chat_enabled", "1") == "1")
        hotkey_categories.push_back(tr("hotkey_menu", "Voice Chat"));
    keyboard_help = new GuiHotkeyHelpOverlay(this, hotkey_categories);

#ifndef __ANDROID__
    if (PreferencesManager::get("music_enabled") == "1")
    {
        threat_estimate = new ThreatLevelEstimate();
        threat_estimate->setCallbacks(
            []()
            {
                LOG(Info, "[crewscreen] Threat estimate reduced, switching to ambient music.");
                soundManager->playMusicSet(findResources("music/ambient/*.ogg"));
            },
            []()
            {
                LOG(Info, "[crewscreen] Threat estimate increased, switching to combat music.");
                soundManager->playMusicSet(findResources("music/combat/*.ogg"));
            }
        );
    }
#endif

    // Initialize and play the impulse engine sound.
    impulse_sound = std::unique_ptr<ImpulseSound>(new ImpulseSound(PreferencesManager::get("impulse_sound_enabled", "2") == "1"));
    utility_beam_sound = std::unique_ptr<UtilityBeamSound>(new UtilityBeamSound());
}

void CrewScreen::destroy()
{
    // Clear any threat estimate before destroying the screen.
    if (threat_estimate) threat_estimate->destroy();
    PObject::destroy();
}

GuiContainer* CrewScreen::getTabContainer()
{
    return main_panel;
}

void CrewScreen::addStationTab(GuiElement* element, CrewPosition position, string name, string icon)
{
    CrewTabInfo info;
    tileViewport();
    element->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    info.position = position;
    info.element = element;

    info.button = new GuiToggleButton(button_strip, "STATION_BUTTON_" + name, name,
        [this, element](bool value)
        {
            showTab(element);
            select_crew_screen_list->hide();
        }
    );
    info.button
        ->setIcon(icon)
        ->setPosition(0.0f, tabs.size() * GuiElement::GuiSizeRow, sp::Alignment::TopLeft)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    if (tabs.size() == 0)
    {
        current_position = position;
        element->show();
        info.button->setValue(true);
        select_crew_screen_button
            ->setText(name)
            ->setIcon(icon);

        keyboard_help->addCategory(getCrewPositionName(position));
    }
    else
    {
        element->hide();
        info.button->setValue(false);
    }

    tabs.push_back(info);
}

void CrewScreen::finishCreation()
{
    select_crew_screen_button->moveToFront();
    select_crew_screen_list->moveToFront();

    // Show Help and Exit buttons in screen selection button strip if
    // touchscreen mode is enabled.
    if (PreferencesManager::get("touchscreen").toInt() == 1)
    {
        const bool allow_exit = PreferencesManager::get("autoconnect") == "";
        int extra_buttons = 1;
        if (allow_exit) extra_buttons++;

        (new GuiButton(button_strip, "HELP_BUTTON", tr("button", "Help"),
            [this]()
            {
                select_crew_screen_list->hide();
                keyboard_help->frame->setVisible(true);
            }
        ))
            ->setPosition(0.0f, tabs.size() * GuiElement::GuiSizeRow, sp::Alignment::TopLeft)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

        // If we're using autoconnect, don't show an exit button.
        if (allow_exit)
        {
            (new GuiButton(button_strip, "EXIT_BUTTON", tr("button", "Exit to ship selection"),
                [this]()
                {
                    destroy();
                    soundManager->stopMusic();
                    impulse_sound->stop();
                    returnToShipSelection(getRenderLayer());
                }
            ))
                ->setPosition(0.0f, static_cast<float>((tabs.size() + 1)) * GuiElement::GuiSizeRow, sp::Alignment::TopLeft)
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        }

        button_strip->setSize(button_strip->getSize().x, GuiElement::GuiSizeRow * (tabs.size() + extra_buttons));
    }
    else
        button_strip->setSize(button_strip->getSize().x, GuiElement::GuiSizeRow * tabs.size());

    message_frame->moveToFront();

    // Init overlays.
    new GuiIndicatorOverlays(main_panel);
    new GuiNoiseOverlay(main_panel);
    new GuiShipDestroyedPopup(this);

    // Hide the screen selection button menu if we're not in touchscreen mode
    // and have fewer than two tabs.
    if (tabs.size() < 2 && PreferencesManager::get("touchscreen").toInt() != 1)
        select_crew_screen_button->hide();

    // Move split view controls up if present.
    if (split_view_controls) split_view_controls->moveToFront();

    keyboard_help->moveToFront();
}

void CrewScreen::update(float delta)
{
    // Destroy screen on disconnect.
    if (game_client && game_client->getStatus() == GameClient::Disconnected)
    {
        destroy();
        soundManager->stopMusic();
        impulse_sound->stop();
        disconnectFromServer();
        returnToMainMenu(getRenderLayer());
        return;
    }

    // If we're using autoconnect, do nothing on escape. Otherwise, go back to
    // ship selection as in the native client.
    if (keys.escape.getDown() && PreferencesManager::get("autoconnect") == "")
    {
        destroy();
        soundManager->stopMusic();
        impulse_sound->stop();
        returnToShipSelection(getRenderLayer());
    }

    // Toggle keyboard help.
    if (keys.help.getDown())
        keyboard_help->frame->setVisible(!keyboard_help->frame->isVisible());

    // On the server, toggle pause.
    if (keys.pause.getDown())
    {
        if (game_server && !gameGlobalInfo->getVictoryFaction())
            engine->setGameSpeed(engine->getGameSpeed() > 0.0f ? 0.0f : 1.0f);
    }

    // Responsively show the 3D viewport if the aspect ratio is wide enough.
    if (viewport)
    {
        if (getRect().size.x < 1250.0f)
        {
            viewport->hide();
            if (split_view_controls) split_view_controls->hide();
            main_panel->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
        }
        else
        {
            viewport->show();
            if (split_view_controls) split_view_controls->show();
            tileViewport();
        }
    }
    else
        main_panel->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Show custom ship function messages if present.
    message_frame->hide();
    if (auto csf = my_spaceship.getComponent<CustomShipFunctions>())
    {
        for (auto& f : csf->functions)
        {
            if (f.crew_positions.has(current_position) && f.type == CustomShipFunctions::Function::Type::Message)
            {
                message_frame->show();
                message_text->setText(f.caption);
                break;
            }
        }
    }

    // Update the impulse engine sound. If we're not the player ship (i.e. we
    // exploded), stop playing the impulse engine sound.
    if (my_spaceship) impulse_sound->update(delta);
    else impulse_sound->stop();

    // Update the utility beam sound.
    utility_beam_sound->update(delta);

    // Local-only split viewport facing hotkeys.
    if (viewport && !split_view_sync && viewport->isVisible())
    {
        using CameraFacing = GuiViewportMainScreen::CameraFacing;
        bool facing_changed = false;
        if (keys.splitview_forward.getDown())
        {
            viewport->setCameraFacing(CameraFacing::Front);
            facing_changed = true;
        }
        if (keys.splitview_left.getDown())
        {
            viewport->setCameraFacing(CameraFacing::Left);
            facing_changed = true;
        }
        if (keys.splitview_right.getDown())
        {
            viewport->setCameraFacing(CameraFacing::Right);
            facing_changed = true;
        }
        if (keys.splitview_back.getDown())
        {
            viewport->setCameraFacing(CameraFacing::Back);
            facing_changed = true;
        }
        if (keys.splitview_target.getDown())
        {
            viewport->setCameraFacing(CameraFacing::Target);
            facing_changed = true;
        }
        if (facing_changed) syncSplitViewButtons();
    }

    // Navigate between stations via keybinds.
    if (keys.next_station.getDown())
        showNextTab(1);
    else if (keys.prev_station.getDown())
        showNextTab(-1);
    else if (keys.station_helms.getDown())
        showTab(findTab(getCrewPositionName(CrewPosition::helmsOfficer)));
    else if (keys.station_weapons.getDown())
        showTab(findTab(getCrewPositionName(CrewPosition::weaponsOfficer)));
    else if (keys.station_engineering.getDown())
        showTab(findTab(getCrewPositionName(CrewPosition::engineering)));
    else if (keys.station_science.getDown())
        showTab(findTab(getCrewPositionName(CrewPosition::scienceOfficer)));
    else if (keys.station_relay.getDown())
        showTab(findTab(getCrewPositionName(CrewPosition::relayOfficer)));
}

void CrewScreen::showNextTab(int offset)
{
    if (tabs.size() < 1) return;
    int current = 0;

    for (unsigned int n = 0; n < tabs.size(); n++)
        if (tabs[n].element->isVisible()) current = n;

    int next = (current + offset + static_cast<int>(tabs.size())) % static_cast<int>(tabs.size());

    showTab(tabs[next].element);
}

void CrewScreen::showTab(GuiElement* element)
{
    if (!element) return;

    for (CrewTabInfo& info : tabs)
    {
        // If this is the selected tab, update its shared elements.
        if (info.element == element)
        {
            current_position = info.position;
            info.element->show();
            info.button->setValue(true);
            select_crew_screen_button->setText(info.button->getText());
            select_crew_screen_button->setIcon(info.button->getIcon());

            std::vector<string> categories = hotkey_categories;
            categories.push_back(getCrewPositionName(current_position));
            keyboard_help->setCategories(categories);

            // Explicitly reset focus after switching tabs, such as when changed
            // via hotkey.
            focus(main_panel);
        }
        else
        {
            info.element->hide();
            info.button->setValue(false);
        }
    }
}

GuiElement* CrewScreen::findTab(string name)
{
    // Return the tab element that matches the string.
    for (CrewTabInfo& info : tabs)
        if (info.button->getText() == name) return info.element;

    return nullptr;
}

void CrewScreen::tileViewport()
{
    if (!viewport) return;

    // Render the 3D viewport on the right side. The controls should use at most
    // 1,200 virtual px (1,000 on SinglePilot or DroneOperations), the viewport
    // takes the rest.
    if (current_position == CrewPosition::singlePilot || current_position == CrewPosition::droneOperations)
    {
        main_panel->setSize(1000.0f, GuiElement::GuiSizeMax);
        main_panel->getLayout().fill_width = false;
        viewport->setPosition(1000.0f, 0.0f, sp::Alignment::TopLeft);
    }
    else
    {
        main_panel->setSize(1200.0f, GuiElement::GuiSizeMax);
        main_panel->getLayout().fill_width = false;
        viewport->setPosition(1200.0f, 0.0f, sp::Alignment::TopLeft);
    }
}

bool CrewScreen::onPointerDown(sp::io::Pointer::Button button, glm::vec2 position, sp::io::Pointer::ID id)
{
    // Pass through most taps/clicks.
    if (GuiCanvas::onPointerDown(button, position, id)) return true;

    // Discard 3D viewport clicks unless we can handle them.
    if (!viewport || split_view_sync || !viewport->isVisible())
        return false;
    if (!viewport->getRect().contains(position))
        return false;

    // Rotate split view if we're handling the tap/click, same pattern as
    // standalone main screen.
    rotateSplitView(position.x < viewport->getCenterPoint().x);
    return true;
}

void CrewScreen::rotateSplitView(bool left)
{
    // If no viewport, don't bother.
    if (!viewport) return;

    GuiViewportMainScreen::CameraFacing next;
    switch (viewport->getCameraFacing())
    {
    case GuiViewportMainScreen::CameraFacing::Front:
        next = left
            ? GuiViewportMainScreen::CameraFacing::Left
            : GuiViewportMainScreen::CameraFacing::Right;
        break;
    case GuiViewportMainScreen::CameraFacing::Left:
        next = left
            ? GuiViewportMainScreen::CameraFacing::Back
            : GuiViewportMainScreen::CameraFacing::Front;
        break;
    case GuiViewportMainScreen::CameraFacing::Back:
        next = left
            ? GuiViewportMainScreen::CameraFacing::Right
            : GuiViewportMainScreen::CameraFacing::Left;
        break;
    case GuiViewportMainScreen::CameraFacing::Right:
        next = left
            ? GuiViewportMainScreen::CameraFacing::Front
            : GuiViewportMainScreen::CameraFacing::Back;
        break;
    default:
        next = GuiViewportMainScreen::CameraFacing::Front;
        break;
    }
    viewport->setCameraFacing(next);
    syncSplitViewButtons();
}

void CrewScreen::syncSplitViewButtons()
{
    if (!viewport) return;

    auto facing = viewport->getCameraFacing();
    if (split_front_button)
        split_front_button->setValue(facing == GuiViewportMainScreen::CameraFacing::Front);
    if (split_back_button)
        split_back_button->setValue(facing == GuiViewportMainScreen::CameraFacing::Back);
    if (split_left_button)
        split_left_button->setValue(facing == GuiViewportMainScreen::CameraFacing::Left);
    if (split_right_button)
        split_right_button->setValue(facing == GuiViewportMainScreen::CameraFacing::Right);
    if (split_target_button)
        split_target_button->setValue(facing == GuiViewportMainScreen::CameraFacing::Target);
}

void CrewScreen::closeSplitViewPopup()
{
    if (split_view_strip) split_view_strip->hide();

    if (split_view_open_button)
    {
        split_view_open_button
            ->setValue(false)
            ->show();
    }
}

void CrewScreen::setDroneViewport(sp::ecs::Entity drone)
{
    if (viewport) viewport->override_entity = drone;
}

void CrewScreen::clearDroneViewport()
{
    if (viewport) viewport->override_entity = sp::ecs::Entity{};
}
