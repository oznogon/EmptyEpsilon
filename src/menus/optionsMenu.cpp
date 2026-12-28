#include "optionsMenu.h"
#include <i18n.h>

#include <algorithm>
#include <vector>

#include "engine.h"
#include "format.h"
#include "hotkeyMenu.h"
#include "main.h"
#include "preferenceManager.h"
#include "scenarioInfo.h"
#include "soundManager.h"
#include "windowManager.h"
#include "dynamicLight.h"
#include "multiplayer_server.h"
#include "gameGlobalInfo.h"
#include "engineThrusterEffect.h"
#include "singularityRenderer.h"
#include "featureDefs.h"
#include "crewPosition.h"
#include "playerInfo.h"
#include "init/textureFiltering.h"
#include "audio/music.h"
#include "graphics/renderTarget.h"
#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <SDL3/SDL_gpu.h>

#include "gui/theme.h"
#include "gui/gui2_overlay.h"
#include "gui/gui2_button.h"
#include "gui/gui2_selector.h"
#include "gui/gui2_scrollcontainer.h"
#include "gui/gui2_togglebutton.h"
#include "gui/gui2_panel.h"
#include "gui/gui2_label.h"
#include "gui/gui2_slider.h"
#include "gui/gui2_listbox.h"
#include "gui/gui2_keyvaluedisplay.h"
#include "gui/gui2_textentry.h"
#include "gui/gui2_tooltip.h"
#include "client/webClientSession.h"

static string getFullscreenText(bool is_fullscreen)
{
    return tr("optionsGraphics", "Window mode: {mode}").format({
        {"mode", is_fullscreen
            ? tr("optionsGraphics", "Fullscreen")
            : tr("optionsGraphics", "Windowed")
        }
    });
}

void exitOptionsMenu(OptionsMenu::ReturnTo return_to, RenderLayer* render_layer)
{
    if (return_to == OptionsMenu::ReturnTo::Main)
        returnToMainMenu(render_layer);
    else if (return_to == OptionsMenu::ReturnTo::ShipSelection)
        returnToShipSelection(render_layer);
    else LOG(Error, "[options] exitOptionsMenu called without a return_to target.");
}

OptionsMenu::OptionsMenu(OptionsMenu::ReturnTo return_to)
: return_to(return_to)
{
    // Draw background elements.
    new GuiOverlay(this, "", GuiTheme::getColor("background"));
    (new GuiOverlay(this, "", glm::u8vec4{255, 255, 255, 255}))
        ->setTextureTiledThemed("background.crosses");

    // Initialize autolayout.
    auto container = new GuiElement(this, "");
    container
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("padding", "50");
    container
        ->setAttribute("layout", "vertical");

    auto top_row = new GuiElement(container, "TOP_ROW_CONTAINER");
    top_row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 20");

    (new GuiLabel(top_row, "HEADER", tr("title", "Options")))
        ->addBackground()
        ->setSize(250.0f, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 20");

    // Options pager selector
    options_selector = new GuiSelector(top_row, "OPTIONS_PAGER",
        [this](int index, string value)
        {
            graphics_page->setVisible(index == 0);
            audio_page->setVisible(index == 1);
            interface_page->setVisible(index == 2);
            autoconnect_page->setVisible(index == 3);
        }
    );
    options_selector
        ->setSize(300.0f, GuiElement::GuiSizeMax)
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopCenter);
    (new GuiTextTooltip(options_selector, "OPTIONS_PAGER_TIP", tr("tooltips", "Switch between graphics, audio, interface, and autoconnect settings.")))->setWidth();

    setTabOptions();

    auto main_panel = new GuiPanel(container, "");
    main_panel
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopCenter)
        ->setSize(800.0f, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");
    main_panel
        ->setAttribute("margin", "0, 0, 0, 20");

    // Options pages
    auto page_row = new GuiScrollContainer(main_panel, "");
    page_row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");
    page_row
        ->setAttribute("padding", "20");

    graphics_page = new GuiElement(page_row, "OPTIONS_GRAPHICS");
    graphics_page
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->show()
        ->setAttribute("layout", "vertical");
    graphics_page->getLayout().match_content_y = true;

    audio_page = new GuiElement(page_row, "OPTIONS_AUDIO");
    audio_page
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->hide()
        ->setAttribute("layout", "vertical");
    audio_page->getLayout().match_content_y = true;

    interface_page = new GuiElement(page_row, "OPTIONS_INTERFACE");
    interface_page
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->hide()
        ->setAttribute("layout", "vertical");
    interface_page->getLayout().match_content_y = true;

    autoconnect_page = new GuiElement(page_row, "OPTIONS_AUTOCONNECT");
    autoconnect_page
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->hide()
        ->setAttribute("layout", "vertical");
    autoconnect_page->getLayout().match_content_y = true;

    setupInterfaceOptions(return_to);
    setupGraphicsOptions();
    setupAudioOptions();
    setupAutoconnectOptions();

    // Bottom GUI.
    // Back button.
    auto bottom_row = new GuiElement(container, "");
    bottom_row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("layout", "horizontal");

    auto* back_button = new GuiButton(bottom_row, "BACK", tr("button", "Back"),
        [this, return_to]()
        {
            // Apply potentially modified font now, in order not to have some
            // half-rendered panel with one font and another.
            sp::RenderTarget::setDefaultFont(main_font);

            // Close this menu, stop the music, and return to the main menu.
            destroy();
            soundManager->stopMusic();
            exitOptionsMenu(return_to, getRenderLayer());
        }
    );
    back_button->setSize(250.0f, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(back_button, "BACK_TIP", tr("tooltips", "Return to the previous screen.")))->setWidth();

    (new GuiElement(bottom_row, "SPACER"))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Save options button.
    auto* save_options_button = new GuiButton(bottom_row, "SAVE_OPTIONS", tr("options", "Save options"),
        []()
        {
            if (getenv("EE_CONF_DIR"))
                PreferencesManager::save(string(getenv("EE_CONF_DIR")) + "/options.ini");
            else if (getenv("HOME"))
                PreferencesManager::save(string(getenv("HOME")) + "/.emptyepsilon/options.ini");
            else
                PreferencesManager::save("options.ini");
        }
    );
    save_options_button->setSize(250.0f, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(save_options_button, "SAVE_OPTIONS_TIP", tr("tooltips", "Save all current settings to the preferences file.")))->setWidth();

    // Browser client: adopt this screen so disconnects tear it down and the
    // session can restore the appropriate screen afterward.
    if (auto* session = WebClientSession::getActive())
        session->manageScreen(this, false);
}

void OptionsMenu::update(float delta)
{
    bool is_fullscreen = false;
    foreach (Window, window, windows)
        if (window->getMode() != Window::Mode::Window) is_fullscreen = true;

    if (is_fullscreen != fullscreen_toggle->getValue())
    {
        fullscreen_toggle
            ->setValue(is_fullscreen)
            ->setText(getFullscreenText(is_fullscreen));
    }

    if (keys.escape.getDown())
    {
        exitOptionsMenu(return_to, getRenderLayer());
        destroy();
        soundManager->stopMusic();
    }
}

void OptionsMenu::setTabOptions()
{
    auto old_index = std::max(0, options_selector->getSelectionIndex());
    auto graphics_label = tr("options_tab", "Graphics");
    auto audio_label = tr("options_tab", "Audio");
    auto interface_label = tr("options_tab", "Interface");
    auto autoconnect_label = tr("options_tab", "Autoconnect");
    options_selector
        ->setOptions({graphics_label, audio_label, interface_label, autoconnect_label})
        ->setSelectionIndex(old_index);
}

static string getThemeDisplayName(const string& theme_name)
{
    auto stream = getResourceStream("gui/" + theme_name + ".theme.txt");
    if (stream)
    {
        string line = stream->readLine();
        while (!line.empty())
        {
            line = line.strip();
            if (line.startswith("# display_name:"))
            {
                string display_name = line.substr(static_cast<int>(strlen("# display_name:"))).strip();
                if (!display_name.empty()) return display_name;
                break;
            }
            line = stream->readLine();
        }
    }
    return theme_name;
}

static string getLanguageDisplayName(const string& code)
{
    static std::unordered_map<string, string> msgids = {
        {"cs", "Czech"},
        {"de", "German"},
        {"en_GB", "English (UK)"},
        {"en_US", "English (US)"},
        {"fr", "French"},
        {"it", "Italian"},
    };

    auto it = msgids.find(code);
    if (it != msgids.end()) return tr("language_name", it->second);
    // Unused dummy to add English to languages for localization
    { string english = tr("language_name", "English"); };

    return code.upper();
}

void OptionsMenu::setupInterfaceOptions(OptionsMenu::ReturnTo return_to)
{
    // Select language
    {
        (new GuiLabel(interface_page, "LANGUAGE_OPTIONS_LABEL", tr("options_section", "Language")))
            ->addBackground()
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

        // Name language by language code in main locale filename.
        std::vector<string> languages = findResources("locale/main.*.po");
        for (string &language : languages)
            language = language.substr(language.find(".") + 1, language.rfind("."));
        std::sort(languages.begin(), languages.end());

        std::vector<string> language_display_names;
        language_display_names.reserve(languages.size());
        for (const auto& code : languages)
            language_display_names.push_back(getLanguageDisplayName(code));

        int default_index = 0;
        auto default_elem = std::find(
            languages.begin(),
            languages.end(),
            PreferencesManager::get("language", "en_US")
        );
        if (default_elem != languages.end())
            default_index = static_cast<int>(default_elem - languages.begin());

        bool language_enabled = !game_server || !gameGlobalInfo || !gameGlobalInfo->main_scenario_script;

        auto language_selector = new GuiSelector(interface_page, "LANGUAGE_SELECTOR",
            [this](int index, string value)
            {
                PreferencesManager::set("language", value);
                i18n::reset();
                i18n::load("locale/main." + value + ".po");
                i18n::load("locale/comms_ship." + value + ".po");
                i18n::load("locale/comms_station." + value + ".po");
                i18n::load("locale/factionInfo." + value + ".po");
                i18n::load("locale/science_db." + value + ".po");
                // Reinit keyboard shortcut labels to new language.
                keys.init();
                // Clear cached scenario metadata.
                ScenarioInfo::clearScenarioCache();
                // Reset options tabs to the new language.
                setTabOptions();
            }
        );
        language_selector
            ->setOptions(language_display_names, languages)
            ->setSelectionIndex(default_index)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(language_selector, "LANGUAGE_SELECTOR_TIP", tr("tooltips", "Change the game's display language.")))->setWidth();

        if (!language_enabled)
            language_selector->disable();

        (new GuiLabel(interface_page, "LANGUAGE_APPLICATION_LABEL",
            language_enabled
                ? tr("options", "Click Back to apply change")
                : tr("options", "Return to the main menu to change language"),
            20.0f))
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeLabel)
            ->setAttribute("margin", "0, 0, 0, 20");
    }

    // GUI theme selection
    {
        std::vector<string> themes = findResources("gui/*.theme.txt");

        // Populate list of themes by first segment of theme filename.
        auto iter = themes.begin();
        while (iter != themes.end())
        {
            *iter = iter->substr(iter->find("/") + 1, iter->find("."));
            if (!GuiTheme::loadTheme(*iter, "gui/" + *iter + ".theme.txt"))
            {
                LOG(Error, "[options] Failed to load theme ", *iter);
                iter = themes.erase(iter);
            }
            else if (!GuiTheme::getTheme(*iter)->getStyle("base")->states[0].font
                     || !GuiTheme::getTheme(*iter)->getStyle("bold")->states[0].font)
            {
                LOG(Error, "[options] Missing base font or bold font for theme ", *iter);
                iter = themes.erase(iter);
            }
            else ++iter;
        }

        std::sort(themes.begin(), themes.end());
        if (themes.size() == 0)
        {
            LOG(Error, "[options] Failed to load any theme, exiting");
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Error", "Failed to load any theme. Are resources missing or invalid? Themes should be in gui/*.theme.txt and not contain errors.", nullptr);
            exit(1);
        }

        std::vector<string> theme_display_names;
        theme_display_names.reserve(themes.size());
        for (const auto& t : themes)
            theme_display_names.push_back(getThemeDisplayName(t));

        int default_index = 0;
        auto default_elem = std::find(themes.begin(), themes.end(), PreferencesManager::get("guitheme", "default"));

        if (default_elem != themes.end())
            default_index = static_cast<int>(default_elem - themes.begin());

        (new GuiLabel(interface_page, "GUI_THEME_OPTIONS_LABEL", tr("options_section", "Interface theme")))
            ->addBackground()
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

        // Show themes selector only if more than one theme is loaded.
        if (themes.size() > 1)
        {
            auto* gui_theme_selector = new GuiSelector(interface_page, "GUI_THEME_SELECTOR",
                [](int index, string theme_name)
                {
                    GuiTheme::setCurrentTheme(theme_name);
                    main_font = GuiTheme::getCurrentTheme()->getStyle("base")->states[0].font;
                    bold_font = GuiTheme::getCurrentTheme()->getStyle("bold")->states[0].font;
                    // Font changes are applied only after clicking Back.
                    PreferencesManager::set("guitheme", theme_name);
                }
            );
            gui_theme_selector
                ->setOptions(theme_display_names, themes)
                ->setSelectionIndex(default_index)
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
            (new GuiTextTooltip(gui_theme_selector, "GUI_THEME_SELECTOR_TIP", tr("tooltips", "Change the visual theme of the interface.")))->setWidth();

            (new GuiLabel(interface_page, "THEME_APPLICATION_LABEL", tr("options", "Click Back to apply change"), 20.0f))
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeLabel)
                ->setAttribute("margin", "0, 0, 0, 20");
        }

        // Tooltip visibility toggle.
        auto* tooltip_toggle = new GuiToggleButton(interface_page, "TOOLTIP_VISIBILITY", tr("tooltips", "Show tooltips"),
            [](bool value)
            {
                PreferencesManager::set("tooltips", value ? "1" : "0");
            }
        );
        tooltip_toggle
            ->setValue(PreferencesManager::get("tooltips", "0") == "1")
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 20");
        (new GuiTextTooltip(tooltip_toggle, "TOOLTIP_VISIBILITY_TIP", tr("tooltips", "Show or hide descriptive tooltips when hovering over controls.")))->setWidth();

        // Lua console popup toggle.
        auto* lua_console_popup_toggle = new GuiToggleButton(interface_page, "LUA_CONSOLE_POPUP", tr("options", "Show Lua console popup"),
            [](bool value)
            {
                PreferencesManager::set("lua_console_popup", value ? "1" : "0");
            }
        );
        lua_console_popup_toggle
            ->setValue(PreferencesManager::get("lua_console_popup", "1") == "1")
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 20");
        (new GuiTextTooltip(lua_console_popup_toggle, "LUA_CONSOLE_POPUP_TIP", tr("tooltips", "Show a popup overlay when Lua log messages are printed. Disable to reduce on-screen distractions.")))->setWidth();
    }

    // Toggle split main screen synchronisation with standalone main screen.
    // If off, show local controls for the split view.
    {
        (new GuiLabel(interface_page, "SPLIT_VIEW_SYNC_OPTIONS_LABEL", tr("Split camera view"), 30.0f))
            ->addBackground()
            ->setSize(GuiElement::GuiSizeMax, 50.0f);

        GuiElement* split_view_row = new GuiElement(interface_page, "SPLIT_VIEW_SYNC_ROW");
        split_view_row
            ->setSize(GuiElement::GuiSizeMax, 50.0f)
            ->setAttribute("layout", "horizontal");

        split_view_sync_toggle = new GuiToggleButton(split_view_row, "SPLIT_VIEW_SYNC", tr("Main screen controls split view"),
            [this](bool value)
            {
                PreferencesManager::set("split_view_sync", value ? "1" : "0");
                split_view_sync_toggle->setText(value
                    ? tr("Main screen controls split view")
                    : tr("Player controls split view")
                );
            }
        );
        split_view_sync_toggle
            ->setValue(PreferencesManager::get("split_view_sync", "1") != "0")
            ->setText(split_view_sync_toggle->getValue()
                ? tr("Main screen controls split view")
                : tr("Player controls split view")
            )
            ->setSize(GuiElement::GuiSizeMax, 50.0f)
            ->setAttribute("margin", "0, 0, 0, 20");
    }
    
    // Control configuration
    {
        (new GuiLabel(interface_page, "CONTROL_OPTIONS_LABEL", tr("options_section", "Control options")))
            ->addBackground()
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

        // Hotkey/bindings config
        auto* configure_bindings_button = new GuiButton(interface_page, "CONFIGURE_BINDINGS", tr("options", "Configure controls"),
            [this, return_to]()
            {
                new HotkeyMenu(return_to);
                destroy();
            }
        );
        configure_bindings_button
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 20");
        (new GuiTextTooltip(configure_bindings_button, "CONFIGURE_BINDINGS_TIP", tr("tooltips", "Open the keyboard, mouse, and controller binding configuration.")))->setWidth();
    }

    // Radar rotation lock options.
    {
        GuiElement* radar_rotation_lock = new GuiElement(interface_page, "RADAR_ROTATION_LOCK");
        radar_rotation_lock
            ->setSize(GuiElement::GuiSizeMax, 220.0f)
            ->setAttribute("layout", "vertical");

        (new GuiLabel(radar_rotation_lock, "CONTROL_OPTIONS_LABEL", tr("options_section", "Radar rotation lock")))
            ->addBackground()
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

        // Helms/Tactical/Single pilot rotation lock.
        GuiElement* lock_row = new GuiElement(radar_rotation_lock, "HELMS_RADAR_LOCK_ROW");
        lock_row
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(lock_row, "HELMS_LOCK_DETAILS", tr("radar_locks", "Helms, tactical, single pilot"), 25.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 10, 0, 0");
        helms_radar_lock_toggle = new GuiToggleButton(lock_row, "HELMS_RADAR_LOCK", tr("radar_locks", "Ship rotates inside radar"),
            [this](bool value)
            {
                PreferencesManager::set(       "helms_radar_lock", value ? "1" : "");
                PreferencesManager::set(    "tactical_radar_lock", value ? "1" : "");
                PreferencesManager::set("single_pilot_radar_lock", value ? "1" : "");

                helms_radar_lock_toggle->setText(value
                    ? tr("radar_locks", "Radar rotates around ship")
                    : tr("radar_locks", "Ship rotates inside radar")
                );
            }
        );
        helms_radar_lock_toggle
            ->setValue(PreferencesManager::get("helms_radar_lock", "0") == "1")
            ->setText(helms_radar_lock_toggle->getValue()
                ? tr("radar_locks", "Radar rotates around ship")
                : tr("radar_locks", "Ship rotates inside radar")
            )
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(helms_radar_lock_toggle, "HELMS_RADAR_LOCK_TIP", tr("tooltips", "Toggles whether rotating the ship rotates the radar frame around the ship, or rotates the ship within a stationary frame.")))->setWidth();

        // Weapons rotation lock.
        lock_row = new GuiElement(radar_rotation_lock, "WEAPONS_RADAR_LOCK_ROW");
        lock_row
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(lock_row, "WEAPONS_LOCK_DETAILS", tr("radar_locks", "Weapons"), 25.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 10, 0, 0");

        weapons_radar_lock_toggle = new GuiToggleButton(lock_row, "WEAPONS_RADAR_LOCK", tr("radar_locks", "Lock"),
            [this](bool value)
            {
                PreferencesManager::set("weapons_radar_lock", value ? "1" : "");

                weapons_radar_lock_toggle->setText(value
                    ? tr("radar_locks", "Radar rotates around ship")
                    : tr("radar_locks", "Ship rotates inside radar")
                );
            }
        );
        weapons_radar_lock_toggle
            ->setValue(PreferencesManager::get("weapons_radar_lock", "0") == "1")
            ->setText(weapons_radar_lock_toggle->getValue()
                ? tr("radar_locks", "Radar rotates around ship")
                : tr("radar_locks", "Ship rotates inside radar")
            )
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(weapons_radar_lock_toggle, "WEAPONS_RADAR_LOCK_TIP", tr("tooltips", "Toggles whether rotating the ship rotates the radar frame around the ship, or rotates the ship within a stationary frame.")))->setWidth();

        // Science/Ops rotation lock.
        lock_row = new GuiElement(radar_rotation_lock, "SCIENCE_RADAR_LOCK_ROW");
        lock_row
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(lock_row, "SCIENCE_LOCK_DETAILS", tr("radar_locks", "Science, operations"), 25.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 10, 0, 0");

        science_radar_lock_toggle = new GuiToggleButton(lock_row, "SCIENCE_RADAR_LOCK", tr("radar_locks", "Lock"),
            [this](bool value)
            {
                PreferencesManager::set("science_radar_lock", value ? "1" : "");
                PreferencesManager::set("operations_radar_lock", value ? "1" : "");

                science_radar_lock_toggle->setText(value
                    ? tr("radar_locks", "Radar rotates around ship")
                    : tr("radar_locks", "Ship rotates inside radar")
                );
            }
        );
        science_radar_lock_toggle
            ->setValue(PreferencesManager::get("science_radar_lock", "0") == "1")
            ->setText(science_radar_lock_toggle->getValue()
                ? tr("radar_locks", "Radar rotates around ship")
                : tr("radar_locks", "Ship rotates inside radar")
            )
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(science_radar_lock_toggle, "SCIENCE_RADAR_LOCK_TIP", tr("tooltips", "Toggles whether rotating the ship rotates the radar frame around the ship, or rotates the ship within a stationary frame.")))->setWidth();
    }

    // Cinematic view options
    {
        (new GuiLabel(interface_page, "CINEMATIC_VIEW_OPTIONS_LABEL", tr("options_section", "Cinematic view options")))
            ->addBackground()
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

        auto initial_camera_sensitivity = PreferencesManager::get("camera_mouse_sensitivity", "0.15").toFloat();
        if (initial_camera_sensitivity <= 0.0f)
        {
            LOG(Warning, "[options] camera_mouse_sensitivity value invalid: ", PreferencesManager::get("camera_mouse_sensitivity", "0.15"));
            initial_camera_sensitivity = 0.15f;
        }

        camera_sensitivity_slider = new GuiBasicSlider(interface_page, "CAMERA_SENSITIVITY_SLIDER", 0.01f, 1.0f, initial_camera_sensitivity,
            [this](float sensitivity)
            {
                PreferencesManager::set("camera_mouse_sensitivity", sensitivity);
                camera_sensitivity_overlay_label->setText(
                    tr("options", "Mouselook sensitivity: {s}").format({
                        {"s", toNearbyIntString(sensitivity * 100.0f)}
                    })
                );
            }
        );
        camera_sensitivity_slider->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(camera_sensitivity_slider, "CAMERA_SENSITIVITY_TIP", tr("tooltips", "Adjust the mouse look sensitivity for the cinematic camera view.")))->setWidth();

        // Override overlay label.
        camera_sensitivity_overlay_label = new GuiLabel(camera_sensitivity_slider, "CAMERA_SENSITIVITY_SLIDER_LABEL",
            tr("options", "Mouselook sensitivity: {s}").format({
                {"s", toNearbyIntString(initial_camera_sensitivity * 100.0f)}
            }), GuiElement::GuiSizeLabel);
        camera_sensitivity_overlay_label->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        // Cinematic fly-by randomization
        auto* randomize_flyby_toggle = new GuiToggleButton(interface_page, "RANDOMIZE_CINEMATIC_FLYBY", tr("options", "Randomize cinematic fly-by angles"),
            [](bool value)
            {
                PreferencesManager::set("camera_flyby_randomized", value ? "1" : "0");
            }
        );
        randomize_flyby_toggle
            ->setValue(PreferencesManager::get("camera_flyby_randomized", "0") == "1")
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(randomize_flyby_toggle, "RANDOMIZE_FLYBY_TIP", tr("tooltips", "Randomize the fly-by camera angle in cinematic view for variety.")))->setWidth();
    }
}

void OptionsMenu::setupGraphicsOptions()
{
    // Quality/performance settings.
    {
        // FSAA configuration.
        int fsaa = std::max(1, windows[0]->getFSAA());
        int fsaa_index = 0;

        // Convert selector index to an FSAA amount.
        switch (fsaa)
        {
        case  8: fsaa_index = 3; break;
        case  4: fsaa_index = 2; break;
        case  2: fsaa_index = 1; break;
        default: fsaa_index = 0; break;
        }

        (new GuiLabel(graphics_page, "QUALITY_LABEL", tr("options_section", "Quality settings")))
            ->addBackground()
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 10");

        // FSAA selector.
        auto* fsaa_selector = new GuiSelector(graphics_page, "FSAA",
            [](int index, string value)
            {
                static const int fsaa[] = {0, 2, 4, 8};
                foreach (Window, window, windows)
                    window->setFSAA(fsaa[index]);
            }
        );
        fsaa_selector
            ->setOptions({
                tr("options", "Full-screen antialiasing:") + " " + tr("options_fsaa", "Off"),
                tr("options", "Full-screen antialiasing:") + " " + tr("options_fsaa",  "2x"),
                tr("options", "Full-screen antialiasing:") + " " + tr("options_fsaa",  "4x"),
                tr("options", "Full-screen antialiasing:") + " " + tr("options_fsaa",  "8x")
            })
            ->setSelectionIndex(fsaa_index)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

        // Don't show FSAA options that aren't available.
        int actual_samples = 0;
        if (sp::gpu::isAvailable())
        {
            auto* device = sp::gpu::getDevice();
            const auto format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            if (SDL_GPUTextureSupportsSampleCount(device, format, SDL_GPU_SAMPLECOUNT_8)) actual_samples = 8;
            else if (SDL_GPUTextureSupportsSampleCount(device, format, SDL_GPU_SAMPLECOUNT_4)) actual_samples = 4;
            else if (SDL_GPUTextureSupportsSampleCount(device, format, SDL_GPU_SAMPLECOUNT_2)) actual_samples = 2;
        }
        if (actual_samples < 8)
        {
            fsaa_selector->removeEntry(3);
            if (actual_samples < 4)
            {
                fsaa_selector->removeEntry(2);
                if (actual_samples < 2)
                    fsaa_selector->removeEntry(1);
            }
        }

        (new GuiTextTooltip(fsaa_selector, "FSAA_TIP", tr("tooltips", "Set the level of full-screen antialiasing for smoother edges. Requires restart.")))->setWidth();

        (new GuiLabel(graphics_page, "THEME_APPLICATION_LABEL", tr("options", "Restart EmptyEpsilon to apply full-screen antialiasing changes"), 20.0f))
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeLabel)
            ->setAttribute("margin", "0, 0, 0, 20");

        // Texture filtering selector, offering only the anisotropic levels the
        // driver supports.
        std::vector<string> filtering_labels;
        std::vector<string> filtering_values;
        for (const auto& mode : textureFilteringModes())
        {
            if (mode.anisotropy > sp::gpu::maxTextureAnisotropy())
                break;
            filtering_labels.push_back(tr("options", "Textures: {filtering}").format({{"filtering", textureFilteringModeLabel(mode)}}));
            filtering_values.push_back(mode.key);
        }
        // A saved level above the driver maximum is clamped at load, which is
        // the last offered level.
        const auto filtering_index = std::min(savedTextureFilteringIndex(), filtering_values.size() - 1);
        (new GuiSelector(graphics_page, "TEXTURE_FILTERING", [](int index, string value) {
            PreferencesManager::set("texture_filtering", value);
        }))
            ->setOptions(filtering_labels, filtering_values)
            ->setSelectionIndex(static_cast<int>(filtering_index))
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

        (new GuiLabel(graphics_page, "TEXTURE_FILTERING_APPLICATION_LABEL", tr("options", "Restart EmptyEpsilon to apply texture filtering change"), 20.0f))
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeLabel)
            ->setAttribute("margin", "0, 0, 0, 20");

        // A saved mode above the driver maximum is applied at the highest
        // supported level; say so instead of silently downgrading.
        if (textureFilteringReduced())
            (new GuiLabel(graphics_page, "TEXTURE_FILTERING_REDUCED_LABEL", tr("options", "Texture filtering reduced to {filtering} by your graphics driver").format({{"filtering", textureFilteringModeLabel(textureFilteringAppliedMode())}}), 20.0f))
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeLabel)
                ->setAttribute("margin", "0, 0, 0, 20");

        // Line drawing mode selector.
        int line_mode_index = (sp::RenderTarget::getLineDrawingMode() == sp::RenderTarget::LineDrawingMode::GL) ? 0 : 1;
        auto* line_mode_selector = new GuiSelector(graphics_page, "GRAPHICS_LINE_DRAWING_MODE",
            [](int index, string value)
            {
                if (index == 1)
                {
                    PreferencesManager::set("line_drawing_mode", "quad");
                    sp::RenderTarget::setLineDrawingMode(sp::RenderTarget::LineDrawingMode::Quad);
                }
                else
                {
                    PreferencesManager::set("line_drawing_mode", "gl");
                    sp::RenderTarget::setLineDrawingMode(sp::RenderTarget::LineDrawingMode::GL);
                }
            }
        );
        line_mode_selector
            ->setOptions({
                tr("options", "Line rendering:") + " " + tr("options_lines", "GL (low quality)"),
                tr("options", "Line rendering:") + " " + tr("options_lines", "Quads (high quality)")
            })
            ->setSelectionIndex(line_mode_index)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(line_mode_selector, "LINE_MODE_TIP", tr("tooltips", "Choose between fast GL line rendering and higher-quality quad rendering.")))->setWidth();

        // Dynamic nebula lighting toggle.
        auto* nebula_lighting_toggle = new GuiToggleButton(graphics_page, "DYNAMIC_NEBULA_LIGHTING", tr("options", "Render dynamic lights in nebula"),
            [](bool value)
            {
                PreferencesManager::set("dynamic_nebula_lighting", value ? "1" : "0");
            }
        );
        nebula_lighting_toggle
            ->setValue(DynamicLightManager::isEnabled())
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(nebula_lighting_toggle, "NEBULA_LIGHTING_TIP", tr("tooltips", "Toggle dynamic lighting effects inside nebula regions for visual atmosphere.")))->setWidth();

        // Nebula fog toggle.
        auto* nebula_fog_toggle = new GuiToggleButton(graphics_page, "NEBULA_FOG", tr("options", "Render fog in nebula"),
            [](bool value)
            {
                PreferencesManager::set("nebula_fog", value ? "1" : "0");
            }
        );
        nebula_fog_toggle
            ->setValue(PreferencesManager::get("nebula_fog", "1") == "1")
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 20");
        (new GuiTextTooltip(nebula_fog_toggle, "NEBULA_FOG_TIP", tr("tooltips", "Toggle visual fog effects that obscure vision inside nebula regions.")))->setWidth();

        // Shader-driven impulse engine thruster effect toggle.
        auto* engine_thruster_shader_toggle = new GuiToggleButton(graphics_page, "ENGINE_THRUSTER_SHADER", tr("options", "Use shader-based impulse engine effects"),
            [](bool value)
            {
                EngineThrusterEffect::setEnabled(value);
                PreferencesManager::set("engine_thruster_shader", value ? "1" : "0");
            }
        );
        engine_thruster_shader_toggle
            ->setValue(EngineThrusterEffect::isEnabled())
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 20");
        (new GuiTextTooltip(engine_thruster_shader_toggle, "ENGINE_THRUSTER_SHADER_TIP", tr("tooltips", "Replace impulse-engine particles with an animated exhaust cone. Applies immediately.")))->setWidth();

        // Shader-based black hole and wormhole rendering toggle.
        auto* singularity_shader_toggle = new GuiToggleButton(graphics_page, "SINGULARITY_SHADER", tr("options", "Use shader-based black hole and wormhole effects"),
            [](bool value)
            {
                SingularityRenderPass::setEnabled(value);
                PreferencesManager::set("singularity_shader", value ? "1" : "0");
            }
        );
        singularity_shader_toggle
            ->setValue(SingularityRenderPass::isEnabled())
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 20");
        (new GuiTextTooltip(singularity_shader_toggle, "SINGULARITY_SHADER_TIP", tr("tooltips", "Replace black hole and wormhole billboards with a ray-traced lensing pass, accretion disk, and wormhole portal. Applies immediately.")))->setWidth();

        // GM screen 3D view toggle.
        auto* gm_3d_view_toggle = new GuiToggleButton(graphics_page, "GM_3D_VIEW", tr("options", "Enable GM screen 3D view"),
            [](bool value)
            {
                PreferencesManager::set("gm_3d_view", value ? "1" : "0");
            }
        );
        gm_3d_view_toggle
            ->setValue(PreferencesManager::get("gm_3d_view", "1") == "1")
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 20");
        (new GuiTextTooltip(gm_3d_view_toggle, "GM_3D_VIEW_TIP", tr("tooltips", "Allow the GM screen to render its map as a 3D viewport. Requires reopening the GM screen.")))->setWidth();

        // Atlas size configuration (only shown when 4K is supported).
        if (sp::RenderTarget::is4KAtlasSupported())
        {
            int atlas_index = 0;
            auto atlas_pref = PreferencesManager::get("atlas_size", "auto");
            if (atlas_pref == "4k") atlas_index = 2;
            else if (atlas_pref == "2k") atlas_index = 1;

            auto* atlas_size_selector = new GuiSelector(graphics_page, "ATLAS_SIZE",
                [](int index, string value)
                {
                    sp::RenderTarget::AtlasSizeMode mode = sp::RenderTarget::AtlasSizeMode::Automatic;
                    string pref_value = "auto";
                    if (index == 2)
                    {
                        mode = sp::RenderTarget::AtlasSizeMode::Force4K;
                        pref_value = "4k";
                    }
                    else if (index == 1)
                    {
                        mode = sp::RenderTarget::AtlasSizeMode::Force2K;
                        pref_value = "2k";
                    }
                    sp::RenderTarget::setAtlasSizeMode(mode);
                    PreferencesManager::set("atlas_size", pref_value);
                }
            );
            atlas_size_selector
                ->setOptions({
                    tr("options", "Texture atlas:") + " " + tr("options_atlas", "Automatic"),
                    tr("options", "Texture atlas:") + " " + tr("options_atlas", "2K (2048x2048)"),
                    tr("options", "Texture atlas:") + " " + tr("options_atlas", "4K (4096x4096)")
                })
                ->setSelectionIndex(atlas_index)
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
            (new GuiTextTooltip(atlas_size_selector, "ATLAS_SIZE_TIP", tr("tooltips", "Set the texture atlas resolution. Higher quality requires more memory. Requires restart.")))->setWidth();

            (new GuiLabel(graphics_page, "ATLAS_APPLICATION_NOTE",
                tr("options", "Restart EmptyEpsilon to apply texture atlas changes"),
                20.0f))
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeLabel)
                ->setAttribute("margin", "0, 0, 0, 20");
        }
    }

    // View/window settings.
    {
        (new GuiLabel(graphics_page, "VIEW_LABEL", tr("options_section", "View settings")))
            ->addBackground()
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 10");

        // Fullscreen toggle.
        fullscreen_toggle = new GuiToggleButton(graphics_page, "FULLSCREEN_TOGGLE", tr("options", "Toggle fullscreen/windowed mode"),
            [this](bool value)
            {
                auto mode = value ? Window::Mode::Fullscreen : Window::Mode::Window;
                foreach (Window, window, windows)
                    window->setMode(mode);

                PreferencesManager::set("fullscreen", value ? "1" : "0");
                fullscreen_toggle->setText(getFullscreenText(value));
            }
        );
        bool is_fullscreen = windows[0]->getMode() != Window::Mode::Window;
        fullscreen_toggle
            ->setValue(is_fullscreen)
            ->setText(getFullscreenText(is_fullscreen))
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

        (new GuiTextTooltip(fullscreen_toggle, "FULLSCREEN_TIP", tr("tooltips", "Switch between fullscreen and windowed display mode.")))->setWidth();

        // VSync toggle.
        auto* vsync_toggle = new GuiToggleButton(graphics_page, "VSYNC_TOGGLE", tr("options", "VSync"),
            [](bool value)
            {
                PreferencesManager::set("vsync", value ? "1" : "0");
                foreach (Window, window, windows)
                    window->setVSync(value);
            }
        );
        vsync_toggle
            ->setValue(PreferencesManager::get("vsync", "1") == "1")
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(vsync_toggle, "VSYNC_TIP", tr("tooltips", "Synchronize rendering with the display refresh rate to prevent tearing. Disable for lower input latency at the cost of possible tearing.")))->setWidth();

        // Frame rate limit selector. Include a custom value from options.ini
        // so an out-of-list setting is visible and can be adjusted.
        std::vector<int> frame_limit_options = {0, 30, 60, 90, 120, 144, 240};
        int frame_limit = PreferencesManager::get("frame_limit", "0").toInt();
        if (frame_limit < 0) frame_limit = 0;
        if (std::find(frame_limit_options.begin(), frame_limit_options.end(), frame_limit) == frame_limit_options.end())
        {
            frame_limit_options.push_back(frame_limit);
            std::sort(frame_limit_options.begin(), frame_limit_options.end());
        }

        std::vector<string> frame_limit_labels;
        std::vector<string> frame_limit_values;
        int frame_limit_index = 0;
        for (size_t n = 0; n < frame_limit_options.size(); n++)
        {
            int limit = frame_limit_options[n];
            if (limit == 0)
                frame_limit_labels.push_back(tr("options", "Frame rate limit:") + " " + tr("options_frame_limit", "Off"));
            else
                frame_limit_labels.push_back(tr("options", "Frame rate limit: {fps} FPS").format({{"fps", string(limit)}}));
            frame_limit_values.push_back(string(limit));
            if (limit == frame_limit) frame_limit_index = static_cast<int>(n);
        }

        auto* frame_limit_selector = new GuiSelector(graphics_page, "FRAME_LIMIT",
            [](int index, string value)
            {
                int limit = value.toInt();
                engine->setFrameLimit(limit);
                PreferencesManager::set("frame_limit", string(limit));
            }
        );
        frame_limit_selector
            ->setOptions(frame_limit_labels, frame_limit_values)
            ->setSelectionIndex(frame_limit_index)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(frame_limit_selector, "FRAME_LIMIT_TIP", tr("tooltips", "Limit the maximum frame rate. Off runs as fast as the system allows, or as fast as VSync permits.")))->setWidth();

        // Field of view slider.
        auto initial_fov = PreferencesManager::get("main_screen_camera_fov", "60").toFloat();
        if (initial_fov <= 30.0f || initial_fov >= 140.0f)
        {
            LOG(Warning, "[options] main_screen_camera_fov value invalid: ", PreferencesManager::get("main_screen_camera_fov"));
            initial_fov = std::clamp(initial_fov, 30.0f, 140.0f);
        }

        graphics_fov_slider = new GuiBasicSlider(graphics_page, "GRAPHICS_FOV_SLIDER", 30.f, 140.0f, initial_fov,
            [this](float fov)
            {
                fov = std::round(fov);
                graphics_fov_slider->setValue(fov);
                PreferencesManager::set("main_screen_camera_fov", fov);
                graphics_fov_overlay_label->setText(tr("options", "Field of view: {fov} degrees").format({
                    {"fov", string(fov, 0)}
                }));
            }
        );
        graphics_fov_slider
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(graphics_fov_slider, "FOV_SLIDER_TIP", tr("tooltips", "Adjust the main screen camera's field of view angle.")))->setWidth();

        // Override overlay label.
        graphics_fov_overlay_label = new GuiLabel(graphics_fov_slider, "GRAPHICS_FOV_SLIDER_LABEL", tr("options", "Field of view: {fov} degrees").format({
            {"fov", string(initial_fov, 0)}
        }), 30.0f);
        graphics_fov_overlay_label->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        // Default draw distance slider.
        auto initial_draw_distance = PreferencesManager::get("default_draw_distance", "25000").toFloat();
        if (initial_draw_distance <= 1000.0f)
        {
            LOG(Warning, "[options] default_draw_distance value invalid: ", initial_draw_distance);
            initial_draw_distance = 25000.0f;
        }
        graphics_draw_distance_slider = new GuiBasicSlider(graphics_page, "GRAPHICS_DRAW_DISTANCE_SLIDER", 1000.0f, 100000.0f, initial_draw_distance,
            [this](float dist)
            {
                dist = std::round(dist / 100.0f) * 100.0f;
                graphics_draw_distance_slider->setValue(dist);
                PreferencesManager::set("default_draw_distance", string(static_cast<int>(dist)));
                graphics_draw_distance_overlay_label->setText(tr("options", "Draw distance: {dist}").format({
                    {"dist", string(static_cast<float>(static_cast<int>(dist / 1000.0f)), 1)}
                }) + DISTANCE_UNIT_1K);
            }
        );
        graphics_draw_distance_slider
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(graphics_draw_distance_slider, "DRAW_DISTANCE_TIP", tr("tooltips", "Set how far the main screen camera renders objects.")))->setWidth();

        graphics_draw_distance_overlay_label = new GuiLabel(graphics_draw_distance_slider, "GRAPHICS_DRAW_DISTANCE_SLIDER_LABEL", tr("options", "Draw distance: {dist}").format({
            {"dist", string(static_cast<float>(static_cast<int>(initial_draw_distance / 1000.0f)), 1)}
        }) + DISTANCE_UNIT_1K, GuiElement::GuiSizeLabel);
        graphics_draw_distance_overlay_label
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        // Multimonitor toggle.
        auto multimonitor_toggle = new GuiToggleButton(graphics_page, "MULTIMONITOR_TOGGLE", tr("options", "Multimonitor mode"),
            [](bool value)
            {
                PreferencesManager::set("multimonitor", value ? "1" : "0");
            }
        );
        multimonitor_toggle
            ->setValue(PreferencesManager::get("multimonitor", "1") == "1")
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        (new GuiTextTooltip(multimonitor_toggle, "MULTIMONITOR_TIP", tr("tooltips", "Toggle multimonitor mode, which opens additional windows for each detected monitor. Requires a restart to take effect.")))->setWidth();

        (new GuiLabel(graphics_page, "MULTIMONITOR_APPLICATION_NOTE",
            tr("options", "Restart EmptyEpsilon to apply multimonitor mode change"),
            20.0f))
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeLabel);
    }

    // Cosmetic shaders section. List only shaders that were discovered and
    // compiled successfully.
    bool any_cosmetic_available = false;
    for (const auto& shader : cosmeticShaders)
    {
        if (shader.available)
        {
            any_cosmetic_available = true;
            break;
        }
    }

    if (any_cosmetic_available)
    {
        (new GuiLabel(graphics_page, "COSMETIC_LABEL", tr("options_section", "Cosmetic shaders"), GuiElement::GuiSizeLabel))
            ->addBackground()
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 10");

        for (size_t i = 0; i < cosmeticShaders.size(); i++)
        {
            if (!cosmeticShaders[i].available) continue;

            string pref_key = "cosmetic_shader_" + cosmeticShaders[i].name;
            auto* toggle = new GuiToggleButton(graphics_page, "COSMETIC_" + cosmeticShaders[i].name,
                cosmeticShaders[i].name,
                [i](bool value)
                {
                    cosmeticShaders[i].processor->enabled = value;
                    PreferencesManager::set("cosmetic_shader_" + cosmeticShaders[i].name, value ? "1" : "0");
                }
            );
            toggle
                ->setValue(cosmeticShaders[i].processor->enabled)
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        }
    }
}

void OptionsMenu::setupAudioOptions()
{
    // Sound volume slider.
    sound_volume_slider = new GuiSlider(audio_page, "SOUND_VOLUME_SLIDER", 0.0f, 100.0f, soundManager->getMasterSoundVolume(),
        [this](float volume)
        {
            soundManager->setMasterSoundVolume(volume);
            sound_volume_overlay_label->setText(tr("options", "Sound effect volume: {volume}%").format({
                {"volume", string(static_cast<int>(soundManager->getMasterSoundVolume()))}
            }));
        }
    );
    sound_volume_slider
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 20");
    (new GuiTextTooltip(sound_volume_slider, "SOUND_VOLUME_TIP", tr("tooltips", "Adjust the volume of sound effects.")))->setWidth();

    // Override overlay label.
    sound_volume_overlay_label = new GuiLabel(sound_volume_slider, "SOUND_VOLUME_SLIDER_LABEL", tr("options", "Sound effect volume: {volume}%").format({
        {"volume", string(static_cast<int>(soundManager->getMasterSoundVolume()))}
    }), 30.0f);
    sound_volume_overlay_label
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Engine playback state.
    (new GuiLabel(audio_page, "IMPULSE_SOUND_LABEL", tr("options_section", "Impulse engine sound")))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 10");

    auto row = new GuiElement(audio_page, "");
    row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("layout", "horizontal");
    row
        ->setAttribute("margin", "0, 0, 0, 20");

    // Determine when engine sound effects are enabled.
    int impulse_enabled_index = PreferencesManager::get("impulse_sound_enabled", "2").toInt();
    auto* impulse_enabled_selector = new GuiSelector(row, "ENGINE_ENABLED", [](int index, string value)
    {
        // 0: Always off
        // 1: Always on
        // 2: On if main screen, off otherwise (default)
        PreferencesManager::set("impulse_sound_enabled", string(index));
    });
    impulse_enabled_selector
        ->setOptions({
            tr("options", "Playback disabled"),
            tr("options", "Play on all screens"),
            tr("options", "Play on main screen only")
        })
        ->setSelectionIndex(impulse_enabled_index)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(impulse_enabled_selector, "IMPULSE_ENABLED_TIP", tr("tooltips", "Choose when impulse engine sounds are audible.")))->setWidth();

    // Impulse engine volume slider.
    impulse_volume_slider = new GuiSlider(row, "IMPULSE_VOLUME_SLIDER", 0.0f, 100.0f, static_cast<float>(PreferencesManager::get("impulse_sound_volume", "50").toInt()),
        [this](float volume)
        {
            PreferencesManager::set("impulse_sound_volume", volume);
            impulse_volume_overlay_label->setText(tr("options", "Volume: {volume}%").format({
                {"volume", string(PreferencesManager::get("impulse_sound_volume", "50").toInt())}
            }));
        }
    );
    impulse_volume_slider
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(impulse_volume_slider, "IMPULSE_VOLUME_TIP", tr("tooltips", "Adjust the volume of impulse engine sounds.")))->setWidth();

    // Override overlay label.
    impulse_volume_overlay_label = new GuiLabel(impulse_volume_slider, "IMPULSE_VOLUME_SLIDER_LABEL", tr("options", "Volume: {volume}%").format({
        {"volume", string(PreferencesManager::get("impulse_sound_volume", "50").toInt())}
    }), GuiElement::GuiSizeLabel);
    impulse_volume_overlay_label
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Music playback state.
    (new GuiLabel(audio_page, "MUSIC_PLAYBACK_LABEL", tr("options_section", "Music")))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 10");

    row = new GuiElement(audio_page, "");
    row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("layout", "horizontal");
    row
        ->setAttribute("margin", "0, 0, 0, 20");

    // Determine when music is enabled.
    int music_enabled_index = PreferencesManager::get("music_enabled", "2").toInt();
    auto* music_enabled_selector = new GuiSelector(row, "MUSIC_ENABLED",
        [](int index, string value)
        {
            // 0: Always off
            // 1: Always on
            // 2: On if main screen, off otherwise (default)
            PreferencesManager::set("music_enabled", string(index));
        }
    );
    music_enabled_selector
        ->setOptions({
            tr("options", "Playback disabled"),
            tr("options", "Play on all screens"),
            tr("options", "Play on main screen only")
        })
        ->setSelectionIndex(music_enabled_index)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
    (new GuiTextTooltip(music_enabled_selector, "MUSIC_ENABLED_TIP", tr("tooltips", "Choose where background music plays.")))->setWidth();

    // Music volume slider.
    music_volume_slider = new GuiSlider(row, "MUSIC_VOLUME_SLIDER", 0.0f, 100.0f, soundManager->getMusicVolume(),
        [this](float volume)
        {
            soundManager->setMusicVolume(volume);
            music_volume_overlay_label->setText(tr("options", "Volume: {volume}%").format({
                {"volume", string(static_cast<int>(soundManager->getMusicVolume()))}
            }));
        }
    );
    music_volume_slider
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 20");
    (new GuiTextTooltip(music_volume_slider, "MUSIC_VOLUME_TIP", tr("tooltips", "Adjust the volume of background music.")))->setWidth();

    // Override overlay label.
    music_volume_overlay_label = new GuiLabel(music_volume_slider, "MUSIC_VOLUME_SLIDER_LABEL", tr("options", "Volume: {volume}%").format({
        {"volume", string(static_cast<int>(soundManager->getMusicVolume()))}
    }), 30.0f);
    music_volume_overlay_label
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Music preview jukebox.

    // Draw list of available music. Grabs every ogg file in the
    // resources/music folder and lists them by filename.
    std::vector<string> ambient_music_filenames = findResources("music/ambient/*.ogg");
    std::sort(ambient_music_filenames.begin(), ambient_music_filenames.end());
    std::vector<string> combat_music_filenames = findResources("music/combat/*.ogg");
    std::sort(combat_music_filenames.begin(), combat_music_filenames.end());

    (new GuiLabel(audio_page, "PREVIEW_LABEL", tr("options_section", "Preview music")))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    GuiListbox* music_list = new GuiListbox(audio_page, "MUSIC_PLAY",
        [](int index, string value)
        {
            soundManager->playMusic(value);
        }
    );

    for (string filename : ambient_music_filenames)
        music_list->addEntry(sp::audio::Music::getTagsDisplayName(filename), filename);
    for (string filename : combat_music_filenames)
        music_list->addEntry(sp::audio::Music::getTagsDisplayName(filename), filename);

    music_list->setSize(GuiElement::GuiSizeMax, 500.0f);
    (new GuiTextTooltip(music_list, "MUSIC_PREVIEW_TIP", tr("tooltips", "Click a music track to play it.")))->setWidth();
}

void OptionsMenu::setupAutoconnectOptions()
{
    (new GuiLabel(autoconnect_page, "AUTOCONNECT_LABEL", tr("options", "Automatic connection")))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 10");

    (new GuiLabel(autoconnect_page, "AUTOCONNECT_DESCRIPTION",
        tr("options", "Automatically connect this client to a server and crew station when EmptyEpsilon starts."), 20.0f))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeLabel)
        ->setAttribute("margin", "0, 0, 0, 20");

    // Crew station selector.
    {
        GuiElement* row = new GuiElement(autoconnect_page, "AUTOCONNECT_SCREEN_ROW");
        row->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        row->setAttribute("layout", "horizontal");
        row->setAttribute("margin", "0, 0, 0, 10");

        (new GuiLabel(row, "AUTOCONNECT_SCREEN_LABEL", tr("options", "Crew station:")))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(250.0f, GuiElement::GuiSizeMax)
            ->setAttribute("margin", "0, 10, 0, 0");

        std::vector<string> station_labels = {tr("options", "Disabled")};
        std::vector<string> station_values = {""};
        for (int n = 0; n < static_cast<int>(CrewPosition::MAX); n++)
        {
            station_labels.push_back(getCrewPositionName(static_cast<CrewPosition>(n)));
            station_values.push_back(string(n + 1));
        }

        string saved_station = PreferencesManager::get("autoconnect", "");
        if (saved_station.find(";") != -1)
            saved_station = saved_station.substr(0, saved_station.find(";"));
        saved_station = saved_station.strip();

        int selected_station = 0;
        for (size_t n = 0; n < station_values.size(); n++)
        {
            if (station_values[n] == saved_station)
            {
                selected_station = static_cast<int>(n);
                break;
            }
        }

        // Accept the textual station names used by older preference files.
        if (selected_station == 0 && !saved_station.empty())
        {
            auto parsed_station = tryParseCrewPosition(saved_station.lower());
            if (parsed_station.has_value())
            {
                string station_value = string(static_cast<int>(*parsed_station) + 1);
                for (size_t n = 0; n < station_values.size(); n++)
                {
                    if (station_values[n] == station_value)
                    {
                        selected_station = static_cast<int>(n);
                        break;
                    }
                }
            }
        }

        auto* station_selector = new GuiSelector(row, "AUTOCONNECT_SCREEN",
            [](int index, string value)
            {
                PreferencesManager::set("autoconnect", value);
            }
        );
        station_selector
            ->setOptions(station_labels, station_values)
            ->setSelectionIndex(selected_station)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
        (new GuiTextTooltip(station_selector, "AUTOCONNECT_SCREEN_TIP", tr("tooltips", "Select the crew station this client connects to automatically. Choose Disabled to return to the main menu.")))->setWidth();
    }

    // Server name.
    {
        GuiElement* row = new GuiElement(autoconnect_page, "AUTOCONNECT_SERVERNAME_ROW");
        row->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        row->setAttribute("layout", "horizontal");
        row->setAttribute("margin", "0, 0, 0, 10");

        (new GuiLabel(row, "AUTOCONNECT_SERVERNAME_LABEL", tr("options", "Server name:")))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(250.0f, GuiElement::GuiSizeMax)
            ->setAttribute("margin", "0, 10, 0, 0");

        auto* server_name_entry = new GuiTextEntry(row, "AUTOCONNECT_SERVERNAME", PreferencesManager::get("autoconnect_servername", ""));
        server_name_entry->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
        server_name_entry->callback([](string value)
        {
            PreferencesManager::set("autoconnect_servername", value);
        });
        (new GuiTextTooltip(server_name_entry, "AUTOCONNECT_SERVERNAME_TIP", tr("tooltips", "Connect to a server with this name on the local network. Ignored when a server address is set.")))->setWidth();
    }

    // Server address.
    {
        GuiElement* row = new GuiElement(autoconnect_page, "AUTOCONNECT_ADDRESS_ROW");
        row->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        row->setAttribute("layout", "horizontal");
        row->setAttribute("margin", "0, 0, 0, 10");

        (new GuiLabel(row, "AUTOCONNECT_ADDRESS_LABEL", tr("options", "Server address:")))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(250.0f, GuiElement::GuiSizeMax)
            ->setAttribute("margin", "0, 10, 0, 0");

        auto* address_entry = new GuiTextEntry(row, "AUTOCONNECT_ADDRESS", PreferencesManager::get("autoconnect_address", ""));
        address_entry->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
        address_entry->callback([](string value)
        {
            PreferencesManager::set("autoconnect_address", value);
        });
        (new GuiTextTooltip(address_entry, "AUTOCONNECT_ADDRESS_TIP", tr("tooltips", "Connect directly to this address, optionally with a port (for example 192.168.1.2:35666).")))->setWidth();
    }

    // Server password.
    {
        GuiElement* row = new GuiElement(autoconnect_page, "AUTOCONNECT_PASSWORD_ROW");
        row->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        row->setAttribute("layout", "horizontal");
        row->setAttribute("margin", "0, 0, 0, 20");

        (new GuiLabel(row, "AUTOCONNECT_PASSWORD_LABEL", tr("options", "Server password:")))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(250.0f, GuiElement::GuiSizeMax)
            ->setAttribute("margin", "0, 10, 0, 0");

        auto* password_entry = new GuiTextEntry(row, "AUTOCONNECT_PASSWORD", PreferencesManager::get("autoconnect_password", ""));
        password_entry->setHidePassword();
        password_entry->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
        password_entry->callback([](string value)
        {
            PreferencesManager::set("autoconnect_password", value);
        });
        (new GuiTextTooltip(password_entry, "AUTOCONNECT_PASSWORD_TIP", tr("tooltips", "Password used when the autoconnected server requires one. Passwords are case-insensitive.")))->setWidth();
    }

    // Main screen control.
    {
        auto* control_main_screen_toggle = new GuiToggleButton(autoconnect_page, "AUTOCONTROLMAINSCREEN",
            tr("options", "Allow this station to control the main screen"),
            [](bool value)
            {
                PreferencesManager::set("autocontrolmainscreen", value ? "1" : "0");
            }
        );
        control_main_screen_toggle
            ->setValue(PreferencesManager::get("autocontrolmainscreen", "0").toInt() != 0)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 20");
        (new GuiTextTooltip(control_main_screen_toggle, "AUTOCONTROLMAINSCREEN_TIP", tr("tooltips", "Allow the automatically connected crew station to also control the main screen.")))->setWidth();
    }

    // Ship selection filter.
    (new GuiLabel(autoconnect_page, "AUTOCONNECT_SHIP_LABEL", tr("options", "Ship selection")))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 10");

    (new GuiLabel(autoconnect_page, "AUTOCONNECT_SHIP_DESCRIPTION",
        tr("options", "Connect to the first ship that matches these filters. Leave a field empty to ignore it."), 20.0f))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeLabel)
        ->setAttribute("margin", "0, 0, 0, 20");

    string ship_filter = PreferencesManager::get("autoconnectship", "solo");
    bool solo = false;
    string ship_faction;
    string ship_callsign;
    string ship_type;
    for (string part : ship_filter.split(";"))
    {
        auto key_value = part.split("=", 1);
        string key = key_value[0].strip().lower();
        if (key.empty())
            continue;

        string value = key_value.size() > 1 ? key_value[1].strip() : "";
        if (key == "solo")
            solo = true;
        else if (key == "faction")
            ship_faction = value;
        else if (key == "callsign")
            ship_callsign = value;
        else if (key == "type")
            ship_type = value;
    }

    // Solo filter.
    GuiElement* solo_row = new GuiElement(autoconnect_page, "AUTOCONNECT_SHIP_SOLO_ROW");
    solo_row->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
    solo_row->setAttribute("layout", "horizontal");
    solo_row->setAttribute("margin", "0, 0, 0, 10");

    (new GuiLabel(solo_row, "AUTOCONNECT_SHIP_SOLO_LABEL", tr("options", "Solo:")))
        ->setAlignment(sp::Alignment::CenterRight)
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->setAttribute("margin", "0, 10, 0, 0");

    // Faction filter.
    GuiTextEntry* faction_entry;
    {
        GuiElement* row = new GuiElement(autoconnect_page, "AUTOCONNECT_SHIP_FACTION_ROW");
        row->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        row->setAttribute("layout", "horizontal");
        row->setAttribute("margin", "0, 0, 0, 10");

        (new GuiLabel(row, "AUTOCONNECT_SHIP_FACTION_LABEL", tr("options", "Faction:")))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(250.0f, GuiElement::GuiSizeMax)
            ->setAttribute("margin", "0, 10, 0, 0");

        faction_entry = new GuiTextEntry(row, "AUTOCONNECT_SHIP_FACTION", ship_faction);
        faction_entry->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    }

    // Callsign filter.
    GuiTextEntry* callsign_entry;
    {
        GuiElement* row = new GuiElement(autoconnect_page, "AUTOCONNECT_SHIP_CALLSIGN_ROW");
        row->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        row->setAttribute("layout", "horizontal");
        row->setAttribute("margin", "0, 0, 0, 10");

        (new GuiLabel(row, "AUTOCONNECT_SHIP_CALLSIGN_LABEL", tr("options", "Callsign:")))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(250.0f, GuiElement::GuiSizeMax)
            ->setAttribute("margin", "0, 10, 0, 0");

        callsign_entry = new GuiTextEntry(row, "AUTOCONNECT_SHIP_CALLSIGN", ship_callsign);
        callsign_entry->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    }

    // Ship type filter.
    GuiTextEntry* type_entry;
    {
        GuiElement* row = new GuiElement(autoconnect_page, "AUTOCONNECT_SHIP_TYPE_ROW");
        row->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
        row->setAttribute("layout", "horizontal");
        row->setAttribute("margin", "0, 0, 0, 20");

        (new GuiLabel(row, "AUTOCONNECT_SHIP_TYPE_LABEL", tr("options", "Ship type:")))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(250.0f, GuiElement::GuiSizeMax)
            ->setAttribute("margin", "0, 10, 0, 0");

        type_entry = new GuiTextEntry(row, "AUTOCONNECT_SHIP_TYPE", ship_type);
        type_entry->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    }

    auto write_ship_filter = [faction_entry, callsign_entry, type_entry](bool solo_value)
    {
        string filter = solo_value ? "solo" : "";
        auto add_filter = [&filter](const string& key, const string& value)
        {
            string trimmed = value.strip();
            if (trimmed.empty())
                return;

            if (!filter.empty())
                filter += ";";
            filter += key + "=" + trimmed;
        };

        add_filter("faction", faction_entry->getText());
        add_filter("callsign", callsign_entry->getText());
        add_filter("type", type_entry->getText());
        PreferencesManager::set("autoconnectship", filter);
    };

    auto* solo_toggle = new GuiToggleButton(solo_row, "AUTOCONNECT_SHIP_SOLO", tr("options", "Only join uncrewed ships"),
        [write_ship_filter](bool value)
        {
            write_ship_filter(value);
        }
    );
    solo_toggle
        ->setValue(solo)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(solo_toggle, "AUTOCONNECT_SHIP_SOLO_TIP", tr("tooltips", "Only join a ship if this crew station is not already occupied.")))->setWidth();

    faction_entry->callback([solo_toggle, write_ship_filter](string value)
    {
        write_ship_filter(solo_toggle->getValue());
    });
    callsign_entry->callback([solo_toggle, write_ship_filter](string value)
    {
        write_ship_filter(solo_toggle->getValue());
    });
    type_entry->callback([solo_toggle, write_ship_filter](string value)
    {
        write_ship_filter(solo_toggle->getValue());
    });
}
