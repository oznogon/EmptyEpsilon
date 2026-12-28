#pragma once

#include "epsilonServer.h"
#include "script/environment.h"
#include "script/callback.h"
#include "gui/gui2_canvas.h"
#include <glm/vec3.hpp>

class GuiRadarView;
class GuiPanel;
class GuiButton;
class GuiScrollFormattedText;
class GuiViewport3D;

class TutorialGame : public Updatable, public GuiCanvas
{
    static P<TutorialGame> instance;
    GuiViewport3D* viewport;
    GuiRadarView* tactical_radar;
    GuiRadarView* long_range_radar;
    GuiElement* station_screen[8];

    GuiPanel* frame;
    GuiScrollFormattedText* text;
    GuiButton* next_button;

    bool repeated_tutorial;
    string filename;
    glm::vec3 camera_position{0.0f};
    float camera_yaw = 0.0f;
    float camera_pitch = 0.0f;
    float camera_roll = 0.0f;
    glm::vec3 last_camera_target{0.0f};
    bool has_last_camera_target = false;
public:
    sp::script::Callback _onNext;

    TutorialGame(bool repeated_tutorial = false, string filename = "tutorial.lua");

    virtual void update(float delta) override;
    virtual void render(sp::RenderTarget& window) override;

    static void setPlayerShip(sp::ecs::Entity ship);

    static void showMessage(string message, bool show_next);
    static void switchViewToMainScreen();
    static void switchViewToTactical();
    static void switchViewToLongRange();
    static void switchViewToScreen(int n);
    static void setMessageToTopPosition();
    static void setMessageToBottomPosition();

    static void onNext(sp::script::Callback callback) { instance->_onNext = callback; }
    static void finish();
    static void quit();
private:
    void hideAllScreens();
    void createScreens();
};

class LocalOnlyGame : public EpsilonServer
{
public:
    LocalOnlyGame() : EpsilonServer(DEFAULT_SERVER_PORT) {}
    //Overide the update function from the game server, so no actuall socket communication is done.
    virtual void update(float delta) override;
};
