#include <SDL3/SDL_main.h>

#include <algorithm>
#include <memory>
#include <set>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string.h>
#include <i18n.h>
#include <multiplayer_proxy.h>
#include <sys/types.h>
#include "textureManager.h"
#include "soundManager.h"
#include "gui/theme.h"
#include "gui/gui2_canvas.h"
#include "gui/gui2_label.h"
#include "gui/gui2_panel.h"
#include "menus/mainMenus.h"
#include "menus/autoConnectScreen.h"
#include "menus/shipSelectionScreen.h"
#include "main.h"
#include "epsilonServer.h"
#include "multiplayer_client.h"
#include "httpScriptAccess.h"
#include "prometheusMetrics.h"
#include "preferenceManager.h"
#include "networkRecorder.h"
#include "tutorialGame.h"
#include "windowManager.h"
#include "init/config.h"
#include "init/resources.h"
#include "init/displaywindows.h"
#include "init/ecs.h"
#include "init/textureFiltering.h"
#include "stdinLuaConsole.h"
#include "client/webClientSession.h"

#include "graphics/renderTarget.h"

#include "hardware/hardwareController.h"
#if WITH_DISCORD
#include "discord.h"
#endif
#if STEAMSDK
#include "steam/steam_api.h"
#include "steamrichpresence.h"
#endif

#include "shaderRegistry.h"
#include "particleEffect.h"
#include "engineThrusterEffect.h"
#include "random.h"
#include "script/environment.h"
#include "gpuShaderRegistry.h"
#include "gpuRender3D.h"
#include "singularityRenderer.h"
#include "systems/planet.h"
#include <graphics/gpuContext.h>

// Global 3D camera properties.
glm::vec3 camera_position;
float camera_yaw;
float camera_pitch;
float camera_roll = 0.0f;

// Global font properties.
sp::Font* main_font;
sp::Font* bold_font;

// Global rendering properties.
RenderLayer* consoleRenderLayer;
RenderLayer* mouseLayer;
PostProcessor* glitchPostProcessor;
PostProcessor* warpPostProcessor;
std::vector<CosmeticShader> cosmeticShaders;
PVector<Window> windows;
std::vector<RenderLayer*> window_render_layers;

// Global GUI layout modes' registration.
#include "gui/layout/vertical.h"
#include "gui/layout/horizontal.h"
GUI_REGISTER_LAYOUT("default", GuiLayout);
GUI_REGISTER_LAYOUT("vertical", GuiLayoutVertical);
GUI_REGISTER_LAYOUT("verticalbottom", GuiLayoutVerticalBottom);
GUI_REGISTER_LAYOUT("verticalcenter", GuiLayoutVerticalCenter);
GUI_REGISTER_LAYOUT("horizontal", GuiLayoutHorizontal);
GUI_REGISTER_LAYOUT("horizontalright", GuiLayoutHorizontalRight);
GUI_REGISTER_LAYOUT("horizontalcenter", GuiLayoutHorizontalCenter);

int runProxyServer()
{
    int port = DEFAULT_SERVER_PORT;
    string password = "";
    int listenPort = DEFAULT_SERVER_PORT;
    string proxy_name = "";
    auto parts = PreferencesManager::get("proxy").split(":");
    string host = parts[0];

    if (parts.size() > 1) port = parts[1].toInt();
    if (parts.size() > 2) password = parts[2].upper();
    if (parts.size() > 3) listenPort = parts[3].toInt();
    if (parts.size() > 4) proxy_name = parts[4];

    if (host == "listen")
        new GameServerProxy(password, listenPort, proxy_name);
    else
        new GameServerProxy(host, port, password, listenPort, proxy_name);

    engine->runMainLoop();
    return 0;
}

PortCheck checkPort(int port_number, const string& tag, int low_port = PORT_RANGE_MIN, int high_port = PORT_RANGE_MAX)
{
    low_port = std::max(low_port, 1);
    high_port = std::min(high_port, 65535);

    if (port_number == 0)
        return PortCheck::UnsetOrInvalid;

    if (port_number < low_port || port_number > high_port)
        return PortCheck::OutOfRange;

    LOG(Debug, tag, " port number ", port_number, " is valid.");
    return PortCheck::Valid;
}

static int getConfiguredServerPort()
{
    const int server_port = PreferencesManager::get("server_port").toInt();

    switch (checkPort(server_port, "[main]", PORT_RANGE_MIN, PORT_RANGE_MAX))
    {
    case PortCheck::Valid:
        return server_port;
    case PortCheck::UnsetOrInvalid:
        LOG(Debug, "[main] server_port is not set or not an integer; using default port ", string(DEFAULT_SERVER_PORT));
        break;
    case PortCheck::OutOfRange:
        LOG(Warning, "[main] server_port ", string(server_port), " is outside of the valid range (", string(PORT_RANGE_MIN), " to ", string(PORT_RANGE_MAX), "); using default port ", string(DEFAULT_SERVER_PORT));
        break;
    }

    return DEFAULT_SERVER_PORT;
}

int main(int argc, char** argv)
{
#ifdef DEBUG
    Logging::setLogLevel(LOGLEVEL_DEBUG);
#else
    Logging::setLogLevel(LOGLEVEL_INFO);
#endif

// Log to STDOUT unless on non-debug Windows builds, which won't have
// terminals for log output.
#if defined(_WIN32) && !defined(DEBUG)
    Logging::setLogFile("EmptyEpsilon.log");
#else
    Logging::setLogStdout();
#endif

    LOG(Info, "[main] Starting EmptyEpsilon...");
#ifdef __EMSCRIPTEN__
    // Set this before SDL video initialization so the Emscripten backend binds
    // keyboard handlers to the document rather than the default #window.
    SDL_SetHint(SDL_HINT_EMSCRIPTEN_KEYBOARD_ELEMENT, "#document");
#endif
    auto configuration_path = initConfiguration(argc, argv);
    const float screenshot_interval = PreferencesManager::get("screenshot_interval", "0").toFloat();
    if (screenshot_interval > 0.0f)
    {
        Window::setAutoScreenshot(
            screenshot_interval,
            PreferencesManager::get("screenshot_prefix", "screenshot")
        );
    }

    const bool client_only = PreferencesManager::get("client_only") != "";
    const bool gui_client = PreferencesManager::get("gui_client") != "";
    const bool render_smoke = PreferencesManager::get("render_smoke") != "";
    const bool headless_mode = PreferencesManager::get("headless") != "";
    // Client-only and headless builds must not initialize SDL video/audio. In
    // Node-hosted wasm there is no `window`; on native headless this avoids
    // opening devices that will never be used.
    new Engine(!client_only && !headless_mode);
    engine->setFrameLimit(PreferencesManager::get("frame_limit", "0").toInt());
    // Deterministic stepping is opt-in. Tests pass fixed_delta=... and
    // frames=... so simulation time is independent of wall-clock speed.
    if (PreferencesManager::get("fixed_delta") != "")
        engine->setFixedTimestep(PreferencesManager::get("fixed_delta").toFloat());
    if (PreferencesManager::get("frames") != "")
        engine->setFrameCount(PreferencesManager::get("frames").toInt());
    if (PreferencesManager::get("seed") != "")
        setRandomSeed(std::strtoull(PreferencesManager::get("seed").c_str(), nullptr, 10));
    initSystemsAndComponents();

#if !defined(DEBUG)
    // Allow overriding log level and output.
    if (PreferencesManager::get("log_level") == "debug")
        Logging::setLogLevel(LOGLEVEL_DEBUG);
    if (PreferencesManager::get("log_output") == "file")
        Logging::setLogFile("EmptyEpsilon.log");
#endif

    if (PreferencesManager::get("headless") == "" && !client_only)
    {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(configuration_path.c_str()), ec);
        if (ec && !(ec == std::errc::file_exists || ec == std::errc::directory_not_empty))
            LOG(Error, "[main] Failed to create configuration directory: ", ec.message());
// On macOS non-debug builds, redirect the log to the configuration directory if
// invoked as an app bundle.
#ifdef __APPLE__
        const char* argv0 = *argv;
        std::string launch_path(argv0);

        // Check if the path ends with .app/Contents/MacOS/
        // If so, we're invoked as an app bundle. Write the log to file.
        size_t pos = launch_path.find(".app/Contents/MacOS/");
        if (pos != std::string::npos)
            Logging::setLogFile(configuration_path + "/EmptyEpsilon.log");
        // If not, we might be invoked as a binary and can log to STDOUT.
        else Logging::setLogStdout();
#endif // __APPLE__
    }

    if (PreferencesManager::get("proxy") != "") return runProxyServer();

    if (PreferencesManager::get("headless") != "" || client_only)
    {
        textureManager.setDisabled(true);
        Logging::setLogStdout();
    }

    initResourcePaths();
    textureManager.setDefaultSmooth(true);
    textureManager.setDefaultRepeated(true);
    applyTextureFilteringPreference();
    i18n::load("locale/main." + PreferencesManager::get("language", "en_US") + ".po");
    if (!client_only && !headless_mode)
        keys.init();

    if (PreferencesManager::get("httpserver").toInt() != 0)
    {
        int port_nr = PreferencesManager::get("httpserver").toInt();
        if (port_nr < 80) port_nr = 80;
        LOG(Info, "[main] Enabling HTTP script access on port: ", port_nr, "\nNOTE: This is potentially a risk!");
        new EEHttpServer(port_nr, PreferencesManager::get("www_directory", "www"));
    }

    if (PreferencesManager::get("headless") == "" && !client_only)
    {
        string theme_name = PreferencesManager::get("guitheme", "default");
        if (!GuiTheme::loadTheme(theme_name, "gui/" + theme_name + ".theme.txt"))
        {
            LOG(Error, "[main] Failed to load " + theme_name + " theme, trying default. Resources missing or contains errors? Check gui/" + theme_name + ".theme.txt");

            if (!GuiTheme::loadTheme("default", "gui/default.theme.txt"))
            {
                // We might try to load the default theme twice, but this should be
                // a rare error case which always exits.
                LOG(Error, "[main] Failed to load default theme, exiting. Check gui/default.theme.txt");
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Error", "Failed to load gui theme, resources missing or contains errors? Check gui/default.theme.txt", nullptr);
                return 1;
            }

            GuiTheme::setCurrentTheme("default");
        }
        else GuiTheme::setCurrentTheme(theme_name);

        // Apply atlas size mode from preferences before window creation.
        {
            auto atlas_pref = PreferencesManager::get("atlas_size", "auto");
            if (atlas_pref == "4k")
                sp::RenderTarget::setAtlasSizeMode(sp::RenderTarget::AtlasSizeMode::Force4K);
            else if (atlas_pref == "2k")
                sp::RenderTarget::setAtlasSizeMode(sp::RenderTarget::AtlasSizeMode::Force2K);
            else
                sp::RenderTarget::setAtlasSizeMode(sp::RenderTarget::AtlasSizeMode::Automatic);
        }

        if (!createDisplayWindows()) return 1;

        const auto& active_theme = GuiTheme::getCurrentTheme();
        main_font = active_theme->getStyle("base")->get(GuiElement::State::Normal).font;
        bold_font = active_theme->getStyle("bold")->get(GuiElement::State::Normal).font;
        if (!main_font || !bold_font)
        {
            LOG(Error, "[main] Can't load UI beacuse either the main and/or bold fonts are missing from the theme.");
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Error", "Failed to load main or bold font, resources missing?", nullptr);
            return 1;
        }

        sp::RenderTarget::setDefaultFont(main_font);
    }
    else if (!client_only) new StdinLuaConsole();

    soundManager->setMusicVolume(PreferencesManager::get("music_volume", "50").toFloat());
    soundManager->setMasterSoundVolume(PreferencesManager::get("sound_volume", "50").toFloat());

    // On Android, this requires the 'record audio' permissions,
    // which is always a scary thing for users.
    // Since there is no way to access it (yet) via a touchscreen, compile out.
#if !defined(ANDROID)
    // Set up voice chat and key bindings.
    if (PreferencesManager::get("voice_chat_enabled", "0") == "1")
    {
        NetworkAudioRecorder* nar = new NetworkAudioRecorder();
        nar->addKeyActivation(&keys.voice_all, 0);
        nar->addKeyActivation(&keys.voice_ship, 1);
    }
#endif

    P<HardwareController> hardware_controller = new HardwareController();
    hardware_controller->loadConfiguration(configuration_path + "/hardware.ini");

#if WITH_DISCORD
    {
        std::filesystem::path discord_sdk{
#ifdef RESOURCE_BASE_DIR
        RESOURCE_BASE_DIR
#endif
        };
        discord_sdk /= std::filesystem::path{ "plugins" } / DynamicLibrary::add_native_suffix("discord_game_sdk");
        new DiscordRichPresence(discord_sdk);
    }
#endif // WITH_DISCORD
#if STEAMSDK
    new SteamRichPresence();
#endif // STEAMSDK

    string tutorial = PreferencesManager::get("tutorial"); // use "00_all.lua" for all tutorials
    string server_scenario = PreferencesManager::get("server_scenario");

    if (render_smoke)
    {
        // Renderer bring-up path: initialize the real window/theme/GUI stack
        // without starting a server or connecting. Used by the WebGPU browser
        // capture test and useful for native GPU debugging.
        auto* canvas = new GuiCanvas(defaultRenderLayer);
        auto* background = new GuiPanel(canvas, "SMOKE_BG");
        background->setPosition(0.0f, 0.0f)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
        auto* label = new GuiLabel(canvas, "SMOKE_LABEL", "EmptyEpsilon WebGPU", 72.0f);
        label->setPosition(0.0f, 0.0f, sp::Alignment::Center)
             ->setSize(900.0f, 120.0f);
        label->addBackground()->setBackgroundColor({28, 42, 66, 255});
        auto* subtitle = new GuiLabel(canvas, "SMOKE_SUBTITLE", "2D GUI render smoke", 28.0f);
        subtitle->setPosition(0.0f, 90.0f, sp::Alignment::Center)
                ->setSize(900.0f, 60.0f);
        const string test_post = PreferencesManager::get("test_post_effect");
        if (test_post == "warp")
        {
            warpPostProcessor->enabled = true;
            warpPostProcessor->setUniform("u_amount", 0.15f);
        }
        else if (test_post == "glitch")
        {
            glitchPostProcessor->enabled = true;
            glitchPostProcessor->setUniform("u_magtitude", 4.0f);
            glitchPostProcessor->setUniform("u_delta", 12.0f);
        }
        LOG(Info, "[main] RENDER_SMOKE_READY");
    }
    else if (client_only || gui_client)
    {
        const int server_port = getConfiguredServerPort();
        const string server_host = PreferencesManager::get("server", "127.0.0.1");
        // client_only is headless; gui_client runs the full window/theme stack
        // and adds the 2D-only WebGuiScreen after the join completes.
        LOG(Info, gui_client ? "[main] GUI client mode: connecting to " : "[main] Client-only mode: connecting to ",
            server_host, ":", server_port);
        new WebClientSession(server_host, server_port,
            PreferencesManager::get("crew_position", "helms"),
            PreferencesManager::get("ship"), gui_client);
    }
    else if (!tutorial.empty())
    {
        bool repeat_tutorial = PreferencesManager::get("repeat_tutorial", "false") == "true";
        LOG(Debug, "[main] Starting tutorial: ", tutorial);
        new TutorialGame(repeat_tutorial, tutorial);
    }
    else if (server_scenario.empty())
        returnToMainMenu(defaultRenderLayer);
    else
    {
        // server_scenario creates a server running the specified scenario
        // using its defined default settings, and launches directly into
        // the ship selection screen instead of the main menu.

        // Create the server to listen on the assigned port, falling back to
        // the default if server_port is unset or invalid.
        const int server_port = getConfiguredServerPort();

        LOG(Info, "[main] Launching server_scenario " + server_scenario + " on port " + string(server_port));
        new EpsilonServer(server_port);

        // Exit returning 1 if server is invalid.
        if(!gameGlobalInfo) return 1;

        if (PreferencesManager::get("server_name") != "") game_server->setServerName(PreferencesManager::get("server_name"));
        if (PreferencesManager::get("server_password") != "") game_server->setPassword(PreferencesManager::get("server_password").upper());
        if (PreferencesManager::get("server_internet") == "1") game_server->registerOnMasterServer(PreferencesManager::get("registry_registration_url", "http://daid.eu/ee/register.php"));
        if (PreferencesManager::get("proxy_registry_url") != "") game_server->registerOnProxyRegistry(PreferencesManager::get("proxy_registry_url"), PreferencesManager::get("proxy_registry_password", ""));

        // Load the scenario and open the ship selection screen.
        gameGlobalInfo->startScenario(server_scenario, loadScenarioSettingsFromPrefs());
        new ShipSelectionScreen();
    }

    engine->runMainLoop();
    hardware_controller->shutdown();

    // Set FSAA and fullscreen defaults from windowManager, and line drawing
    // defaults from renderTarget.
    if (windows.size() > 0)
    {
        PreferencesManager::set("fsaa", windows[0]->getFSAA());
        PreferencesManager::set("fullscreen", static_cast<int>(windows[0]->getMode()));

        if (PreferencesManager::get("line_drawing_mode", "quad") == "quad")
            sp::RenderTarget::setLineDrawingMode(sp::RenderTarget::LineDrawingMode::Quad);
        else
            sp::RenderTarget::setLineDrawingMode(sp::RenderTarget::LineDrawingMode::GL);
    }

    // Sync atlas size mode back to preferences.
    {
        auto mode = sp::RenderTarget::getAtlasSizeMode();
        switch (mode)
        {
        case sp::RenderTarget::AtlasSizeMode::Force4K:
            PreferencesManager::set("atlas_size", "4k");
            break;
        case sp::RenderTarget::AtlasSizeMode::Force2K:
            PreferencesManager::set("atlas_size", "2k");
            break;
        default:
            PreferencesManager::set("atlas_size", "auto");
            break;
        }
    }

    // Set the default music_, sound_, and engine_volume to the current volume.
    PreferencesManager::set("music_volume", soundManager->getMusicVolume());
    PreferencesManager::set("sound_volume", soundManager->getMasterSoundVolume());
    PreferencesManager::set("engine_volume", PreferencesManager::get("engine_volume", "50"));

    // Enable music and engine sounds on the main screen only by default.
    if (PreferencesManager::get("music_enabled").empty())
        PreferencesManager::set("music_enabled", "2");

    if (PreferencesManager::get("engine_enabled").empty())
        PreferencesManager::set("engine_enabled", "2");

    // Save options and keybindings unless running headless/client-only.
    if (!client_only && !headless_mode)
    {
        PreferencesManager::save(configuration_path + "/options.ini");
        sp::io::Keybinding::saveKeybindings(configuration_path + "/keybindings.json");
    }

    // Clean up vfx.
    ParticleEngine::cleanup();
    EngineThrusterEffect::cleanup();

    if (sp::gpu::isAvailable())
    {
        SingularityRenderPass::shutdown();
        shutdownPlanetRenderer();
        GpuShaderRegistry::shutdown(sp::gpu::getDevice());
        Gpu3D::releaseAll(sp::gpu::getDevice());
    }
    windows.clear();

    // gameGlobalInfo is null if no server was ever started.Reset it only if it
    // exists.
    if (gameGlobalInfo) gameGlobalInfo->reset();

    // Close Steam P2P sockets before the Steam API shuts down. If the server
    // or client is still alive, its Steam sockets remain open at shutdown and
    // SteamNetworkingSockets aborts. Destroy and release them here instead.
    if (game_server.isAlive()) game_server->destroy();
    delete engine;
    gameGlobalInfo = nullptr;
    game_client = nullptr;
    game_server = nullptr;
    sp::script::Environment::shutdown();
#ifdef STEAMSDK
    SteamAPI_Shutdown();
#endif

    return 0;
}

bool isGuiClient()
{
    return PreferencesManager::get("gui_client") != "";
}

void returnToMainMenu(RenderLayer* render_layer)
{
    // Browser clients have no main menu. A screen-level return restores ship
    // selection; a disconnect return goes back to the reconnect status owner.
    if (isGuiClient())
    {
        if (auto* session = WebClientSession::getActive())
            session->returnToMainMenu();
        else
            LOG(Warning, "[client] Blocked return to main menu for GUI client");
        return;
    }

    // Handle secondary monitors
    if (render_layer != defaultRenderLayer)
    {
        returnToShipSelection(render_layer);
        return;
    }

    string headless = PreferencesManager::get("headless", "");
    if (!headless.empty())
    {
        // Create the server to listen on the assigned port, falling back to
        // the default if server_port is unset or invalid.
        const int headless_port = getConfiguredServerPort();

        LOG(Info, "[main] Launching scenario " + headless + " as a headless server on port " + string(headless_port));
        new EpsilonServer(headless_port);

        if (PreferencesManager::get("headless_name") != "") game_server->setServerName(PreferencesManager::get("headless_name"));
        if (PreferencesManager::get("headless_password") != "") game_server->setPassword(PreferencesManager::get("headless_password").upper());
        if (PreferencesManager::get("headless_internet") == "1") game_server->registerOnMasterServer(PreferencesManager::get("registry_registration_url", "http://daid.eu/ee/register.php"));
        if (PreferencesManager::get("proxy_registry_url") != "") game_server->registerOnProxyRegistry(PreferencesManager::get("proxy_registry_url"), PreferencesManager::get("proxy_registry_password", ""));
        gameGlobalInfo->startScenario(headless, loadScenarioSettingsFromPrefs());

        if (PreferencesManager::get("startpaused") != "1")
            engine->setGameSpeed(1.0f);

        // Test hook: tells fixtures that the scenario has finished loading.
        LOG(Info, "[main] SCENARIO_READY scenario=", headless, " port=", headless_port);
    }
    else if (!PreferencesManager::get("autoconnect").empty())
    {
        auto value = PreferencesManager::get("autoconnect");

        std::vector<AutoConnectPosition> window_positions;
        for (auto part : value.split(";"))
            window_positions.push_back(AutoConnectPosition(part));

        new AutoConnectScreen(window_positions, PreferencesManager::get("autocontrolmainscreen").toInt(), PreferencesManager::get("autoconnectship", "solo"));
    }
    else new MainMenu();
}

void returnToShipSelection(RenderLayer* render_layer)
{
    if (isGuiClient())
    {
        if (auto* session = WebClientSession::getActive())
            session->showShipSelection();
        return;
    }

    if (render_layer != defaultRenderLayer)
    {
        for (size_t n = 0; n < window_render_layers.size(); n++)
        {
            if (window_render_layers[n] == render_layer)
                new SecondMonitorScreen(static_cast<int>(n));
        }
    }
    // If we're using autoconnect, return to the autoconnect screen instead
    // of ship selection. returnToMainMenu will handle this.
    else
    {
        if (PreferencesManager::get("autoconnect") != "")
            returnToMainMenu(render_layer);
        else
            new ShipSelectionScreen();
    }
}

void returnToOptionMenu(OptionsMenu::ReturnTo return_to)
{
    new OptionsMenu(return_to);
}

std::unordered_map<string, string> loadScenarioSettingsFromPrefs()
{
    string preferenceValue = PreferencesManager::get("scenario_settings");

    std::unordered_map<string, string> settings = {};
    if (preferenceValue == "") return settings;

    for (string setting : preferenceValue.split(";"))
    {
        auto [key, value] = setting.partition("=");
        if (!key.empty() && !value.empty())
            settings[key.strip()] = value.strip();
    }

    return settings;
}
