#pragma once

#include <glm/vec3.hpp>
#include <vector>
#include "graphics/font.h"
#include "Renderable.h"
#include "postProcessManager.h"
#include "menus/optionsMenu.h"

extern glm::vec3 camera_position;
extern float camera_yaw;
extern float camera_pitch;
extern float camera_roll;
extern sp::Font* main_font;
extern sp::Font* bold_font;
extern RenderLayer* consoleRenderLayer;
extern RenderLayer* mouseLayer;
extern PostProcessor* glitchPostProcessor;
extern PostProcessor* warpPostProcessor;
extern PVector<Window> windows;
extern std::vector<RenderLayer*> window_render_layers;

struct CosmeticShader
{
    string name;
    PostProcessor* processor;
    // False when the shader could not be discovered/compiled. Unavailable
    // shaders stay in the render chain (disabled) but are hidden from the
    // options menu.
    bool available = false;
};
extern std::vector<CosmeticShader> cosmeticShaders;

bool isGuiClient();

enum class PortCheck
{
    Valid,
    UnsetOrInvalid,
    OutOfRange,
};

constexpr int PORT_RANGE_MIN = 1024;
constexpr int PORT_RANGE_MAX = 65535;

// Parse and validate network port numbers, especially those provided via
// PreferencesManager.
PortCheck checkPort(int port_number, const string& tag, int low_port, int high_port);
void returnToMainMenu(RenderLayer*);
void returnToShipSelection(RenderLayer*);
void returnToOptionMenu(OptionsMenu::ReturnTo return_to=OptionsMenu::ReturnTo::Main);
std::unordered_map<string, string> loadScenarioSettingsFromPrefs();
