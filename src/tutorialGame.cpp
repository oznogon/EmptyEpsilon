#include "tutorialGame.h"
#include <i18n.h>
#include "playerInfo.h"
#include "preferenceManager.h"
#include "main.h"
#include "script.h"
#include "gameGlobalInfo.h"

#include "components/collision.h"
#include "screenComponents/viewport3d.h"

#include "screens/crew6/helmsScreen.h"
#include "screens/crew6/weaponsScreen.h"
#include "screens/crew6/engineeringScreen.h"
#include "screens/crew6/scienceScreen.h"
#include "screens/crew6/relayScreen.h"
#include "screens/crew4/tacticalScreen.h"
#include "screens/crew4/operationsScreen.h"

#include "menus/luaConsole.h"

#include "gui/theme.h"
#include "gui/gui2_panel.h"
#include "gui/gui2_scrolltextcontainer.h"
#include "gui/gui2_button.h"

#include "screenComponents/viewport3d.h"
#include "screenComponents/radarView.h"
#include "screenComponents/indicatorOverlays.h"

P<TutorialGame> TutorialGame::instance;

TutorialGame::TutorialGame(bool repeated_tutorial, string filename)
{
    instance = this;
    new LocalOnlyGame();

    // Draw background elements.
    new GuiOverlay(this, "", GuiTheme::getColor("background"));
    (new GuiOverlay(this, "", glm::u8vec4{255, 255, 255, 255}))
        ->setTextureTiledThemed("background.crosses");

    this->viewport = nullptr;
    this->repeated_tutorial = repeated_tutorial;
    this->filename = filename;

    gameGlobalInfo->startScenario(this->filename);

    gameGlobalInfo->main_scenario_script->setGlobal("tutorial_setPlayerShip", &TutorialGame::setPlayerShip);
    gameGlobalInfo->main_scenario_script->setGlobal("tutorial_switchViewToMainScreen", &TutorialGame::switchViewToMainScreen);
    gameGlobalInfo->main_scenario_script->setGlobal("tutorial_switchViewToTactical", &TutorialGame::switchViewToTactical);
    gameGlobalInfo->main_scenario_script->setGlobal("tutorial_switchViewToLongRange", &TutorialGame::switchViewToLongRange);
    gameGlobalInfo->main_scenario_script->setGlobal("tutorial_switchViewToScreen", &TutorialGame::switchViewToScreen);
    gameGlobalInfo->main_scenario_script->setGlobal("tutorial_showMessage", &TutorialGame::showMessage);
    gameGlobalInfo->main_scenario_script->setGlobal("tutorial_setMessageToTopPosition", &TutorialGame::setMessageToTopPosition);
    gameGlobalInfo->main_scenario_script->setGlobal("tutorial_setMessageToBottomPosition", &TutorialGame::setMessageToBottomPosition);
    gameGlobalInfo->main_scenario_script->setGlobal("tutorial_onNext", &TutorialGame::onNext);
    gameGlobalInfo->main_scenario_script->setGlobal("tutorial_finish", &TutorialGame::finish);

    auto res = gameGlobalInfo->main_scenario_script->call<void>("tutorial_init");
    LuaConsole::checkResult(res);
}

void TutorialGame::createScreens()
{
    viewport = new GuiViewport3D(this, "");
    viewport
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopLeft)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    tactical_radar = new GuiRadarView(this, "TACTICAL", nullptr);
    tactical_radar
        ->setRangeIndicatorStepSize(1000.0f)
        ->shortRange()
        ->enableCallsigns()
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopLeft)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->hide();

    long_range_radar = new GuiRadarView(this, "LONG_RANGE", nullptr);
    long_range_radar
        ->setRangeIndicatorStepSize(5000.0f)
        ->longRange()
        ->enableCallsigns()
        ->setFogOfWarStyle(GuiRadarView::NebulaFogOfWar)
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopLeft)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->hide();

    station_screen[0] = new HelmsScreen(this);
    station_screen[1] = new WeaponsScreen(this);
    station_screen[2] = new EngineeringScreen(this);
    station_screen[3] = new ScienceScreen(this);
    station_screen[4] = new RelayScreen(this, true);
    station_screen[5] = new TacticalScreen(this);
    station_screen[6] = new EngineeringScreen(this, CrewPosition::engineeringPlus);
    station_screen[7] = new OperationScreen(this);

    for (int n = 0; n < 8; n++)
        station_screen[n]
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
            ->setPosition(0.0f, 0.0f, sp::Alignment::TopLeft);

    new GuiIndicatorOverlays(this);

    frame = new GuiPanel(this, "");
    frame
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopCenter)
        ->setSize(900.0f, 230.0f)
        ->hide();

    text = new GuiScrollFormattedText(frame, "", "");
    text
        ->setTextSize(20.0f)
        ->setPosition(20.0f, 20.0f, sp::Alignment::TopLeft)
        ->setSize(860.0f /* 900.0f - 40.0f */, 160.0f /* 200.0f - 40.0f */);

    next_button = new GuiButton(frame, "", tr("tutorial-next-step", "Next"),
        [this]()
        {
            LuaConsole::checkResult(_onNext.call<void>());
        }
    );
    next_button
        ->setPosition(-20.0f, -20.0f, sp::Alignment::BottomRight)
        ->setSize(300.0f, 30.0f);

    if (repeated_tutorial)
    {
        (new GuiButton(this, "", tr("tutorial-restart", "Reset"),
            []()
            {
                finish();
            }
        ))
            ->setPosition(-20.0f, 20.0f, sp::Alignment::TopRight)
            ->setSize(120.0f, GuiElement::GuiSizeRow);
    }
    hideAllScreens();

    engine->setGameSpeed(1.0f);
}

void TutorialGame::render(sp::RenderTarget& window)
{
    if (viewport)
    {
        viewport->camera_position = camera_position;
        viewport->camera_yaw = camera_yaw;
        viewport->camera_pitch = camera_pitch;
        viewport->camera_roll = camera_roll;
    }
    GuiCanvas::render(window);
}

void TutorialGame::update(float delta)
{
    // quit(), don't finish(); finish can choose to loop
    if (keys.escape.getDown()) quit();

    if (!my_spaceship) return;

    auto pc = my_spaceship.getComponent<PlayerControl>();
    auto physics = my_spaceship.getComponent<sp::Transform>();
    float target_camera_yaw = physics
        ? physics->getRotation()
        : 0.0f;

    switch (pc ? pc->main_screen_setting : MainScreenSetting::Front)
    {
    case MainScreenSetting::Back:  target_camera_yaw += 180.0f; break;
    case MainScreenSetting::Left:  target_camera_yaw -=  90.0f; break;
    case MainScreenSetting::Right: target_camera_yaw +=  90.0f; break;
    default: break;
    }

    camera_pitch = 30.0f;

    const float camera_ship_distance = 420.0f;
    const float camera_ship_height = 420.0f;
    glm::vec2 cameraPosition2D = (physics ? physics->getPosition() : glm::vec2{0, 0}) + vec2FromAngle(target_camera_yaw) * -camera_ship_distance;
    glm::vec3 targetCameraPosition(cameraPosition2D.x, cameraPosition2D.y, camera_ship_height);
    constexpr float camera_snap_distance = 2000.0f;
    const bool target_jumped = has_last_camera_target
        && glm::length2(last_camera_target - targetCameraPosition)
            > camera_snap_distance * camera_snap_distance;
    const bool first_frame_jump = !has_last_camera_target
        && glm::length2(camera_position - targetCameraPosition)
            > camera_snap_distance * camera_snap_distance;
    last_camera_target = targetCameraPosition;
    has_last_camera_target = true;

    if (target_jumped || first_frame_jump)
    {
        camera_position = targetCameraPosition;
        camera_yaw = target_camera_yaw;
    }
    else
    {
        camera_position = camera_position * 0.9f + targetCameraPosition * 0.1f;
        camera_yaw += angleDifference(camera_yaw, target_camera_yaw) * 0.1f;
    }
}

void TutorialGame::setPlayerShip(sp::ecs::Entity ship)
{
    my_player_info->commandSetShip(ship);

    if (instance->viewport == nullptr) instance->createScreens();
}

void TutorialGame::showMessage(string message, bool show_next)
{
    if (instance->viewport == nullptr) return;

    instance->frame->show();
    instance->text->setText(message);

    if (show_next)
    {
        instance->next_button->show();
        instance->frame->setSize(900.0f, 230.0f);
    }
    else
    {
        instance->next_button->hide();
        instance->frame->setSize(900.0f, 200.0f);
    }
}

void TutorialGame::switchViewToMainScreen()
{
    if (instance->viewport == nullptr) return;

    instance->hideAllScreens();
    instance->viewport->show();
}

void TutorialGame::switchViewToTactical()
{
    if (instance->viewport == nullptr) return;

    instance->hideAllScreens();
    instance->tactical_radar->show();
}

void TutorialGame::switchViewToLongRange()
{
    if (instance->viewport == nullptr) return;

    instance->hideAllScreens();
    instance->long_range_radar->show();
}

void TutorialGame::switchViewToScreen(int n)
{
    if (instance->viewport == nullptr) return;
    if (n < 0 || n >= 8) return;

    instance->hideAllScreens();
    instance->station_screen[n]->show();
}

void TutorialGame::setMessageToTopPosition()
{
    if (instance->viewport == nullptr) return;

    instance->frame->setPosition(0.0f, 0.0f, sp::Alignment::TopCenter);
}

void TutorialGame::setMessageToBottomPosition()
{
    if (instance->viewport == nullptr) return;

    instance->frame->setPosition(0.0f, -50.0f, sp::Alignment::BottomCenter);
}

void TutorialGame::finish()
{
    if (instance->repeated_tutorial)
    {
        sp::ecs::Entity::destroyAllEntities();
        instance->hideAllScreens();

        gameGlobalInfo->startScenario(instance->filename);

        gameGlobalInfo->main_scenario_script->setGlobal("tutorial_setPlayerShip", &TutorialGame::setPlayerShip);
        gameGlobalInfo->main_scenario_script->setGlobal("tutorial_switchViewToMainScreen", &TutorialGame::switchViewToMainScreen);
        gameGlobalInfo->main_scenario_script->setGlobal("tutorial_switchViewToTactical", &TutorialGame::switchViewToTactical);
        gameGlobalInfo->main_scenario_script->setGlobal("tutorial_switchViewToLongRange", &TutorialGame::switchViewToLongRange);
        gameGlobalInfo->main_scenario_script->setGlobal("tutorial_switchViewToScreen", &TutorialGame::switchViewToScreen);
        gameGlobalInfo->main_scenario_script->setGlobal("tutorial_showMessage", &TutorialGame::showMessage);
        gameGlobalInfo->main_scenario_script->setGlobal("tutorial_setMessageToTopPosition", &TutorialGame::setMessageToTopPosition);
        gameGlobalInfo->main_scenario_script->setGlobal("tutorial_setMessageToBottomPosition", &TutorialGame::setMessageToBottomPosition);
        gameGlobalInfo->main_scenario_script->setGlobal("tutorial_onNext", &TutorialGame::onNext);
        gameGlobalInfo->main_scenario_script->setGlobal("tutorial_finish", &TutorialGame::finish);

        auto res = gameGlobalInfo->main_scenario_script->call<void>("tutorial_init");
        LuaConsole::checkResult(res);
    }
    else quit();
}

void TutorialGame::quit()
{
    disconnectFromServer();
    returnToMainMenu(instance->getRenderLayer());
    instance->destroy();
}

void TutorialGame::hideAllScreens()
{
    if (viewport == nullptr) return;

    viewport->hide();
    tactical_radar->hide();
    long_range_radar->hide();

    for (int n = 0; n < 8; n++)
        station_screen[n]->hide();
}

void LocalOnlyGame::update(float delta)
{
}
