#include "serverCreationScreen.h"
#include <i18n.h>
#include "preferenceManager.h"
#include "shipSelectionScreen.h"
#include "gameGlobalInfo.h"
#include "epsilonServer.h"
#include "scenarioInfo.h"
#include "main.h"
#include "clipboard.h"

#include "gui/theme.h"
#include "gui/gui2_label.h"
#include "gui/gui2_listbox.h"
#include "gui/gui2_overlay.h"
#include "gui/gui2_panel.h"
#include "gui/gui2_scrolltextcontainer.h"
#include "gui/gui2_selector.h"
#include "gui/gui2_textentry.h"
#include "gui/gui2_togglebutton.h"
#include "gui/gui2_tooltip.h"

ServerSetupScreen::ServerSetupScreen()
{
    // Draw background elements.
    new GuiOverlay(this, "", GuiTheme::getColor("background"));
    (new GuiOverlay(this, "", glm::u8vec4{255, 255, 255, 255}))
        ->setTextureTiledThemed("background.crosses");

    // Layout elements.
    GuiElement* container = new GuiElement(this, "CONTAINER");
    container
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("padding", "50");
    container
        ->setAttribute("layout", "vertical");

    (new GuiLabel(container, "HEADER", tr("server_creation", "Host game")))
        ->addBackground()
        ->setSize(250.0f, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 20");

    GuiElement* column = new GuiElement(container, "COLUMN");
    column
        ->setSize(800.0f, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");
    column
        ->setAttribute("alignment", "topcenter");

    // Server configuration section.
    (new GuiLabel(column, "CONFIG_LABEL", tr("server_creation", "Server configuration")))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 10");

    // Server name row.
    GuiElement* row = new GuiElement(column, "");
    row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("layout", "horizontal");

    (new GuiLabel(row, "NAME_LABEL", tr("server_creation", "Server name:")))
        ->setAlignment(sp::Alignment::CenterRight)
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->setAttribute("margin", "0, 10, 0, 0");

    server_name = new GuiTextEntry(row, "SERVER_NAME", "server");
    server_name->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(server_name, "SERVER_NAME_TIP", tr("tooltips", "Set the name that appears in the server browser for other players.")))->setWidth();

    // Server password row.
    row = new GuiElement(column, "");
    row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("layout", "horizontal");

    (new GuiLabel(row, "PASSWORD_LABEL", tr("server_creation", "Server password:")))
        ->setAlignment(sp::Alignment::CenterRight)
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->setAttribute("margin", "0, 10, 0, 0");

    server_password = new GuiTextEntry(row, "SERVER_PASSWORD", "");
    server_password->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(server_password, "SERVER_PASSWORD_TIP", tr("tooltips", "Set a password to restrict who can join your game. Leave empty for no password.")))->setWidth();

    // GM control code row.
    row = new GuiElement(column, "");
    row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("layout", "horizontal");

    (new GuiLabel(row, "GM_CONTROL_CODE_LABEL", tr("server_creation", "GM control code:")))
        ->setAlignment(sp::Alignment::CenterRight)
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->setAttribute("margin", "0, 10, 0, 0");

    gm_password = new GuiTextEntry(row, "GM_CONTROL_CODE", "");
    gm_password->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(gm_password, "GM_CODE_TIP", tr("tooltips", "Set the control code players must enter to access game master functions.")))->setWidth();

    // LAN/Internet row.
    row = new GuiElement(column, "");
    row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("layout", "horizontal");

    (new GuiLabel(row, "LAN_INTERNET_LABEL", tr("server_creation", "List on internet registry:")))
        ->setAlignment(sp::Alignment::CenterRight)
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->setAttribute("margin", "0, 10, 0, 0");

    server_visibility = new GuiToggleButton(row, "LAN_INTERNET_SELECT", tr("server_creation", "No"),
        [this](bool active)
        {
            if (active)
                server_visibility->setText(tr("server_creation", "Yes") + " (" + PreferencesManager::get("registry_registration_url", DEFAULT_REGISTRY) + ")");
            else server_visibility->setText(tr("server_creation", "No"));
        }
    );
    server_visibility
        ->setValue(false)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(server_visibility, "SERVER_VISIBILITY_TIP", tr("tooltips", "List this server on the internet master registry so players can find it online.")))->setWidth();

    row = new GuiElement(column, "");
    row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("layout", "horizontal");
    row
        ->setAttribute("margin", "0, 0, 0, 20");

    (new GuiLabel(row, "SERVER_PORT", tr("server_creation", "Server port:")))
        ->setAlignment(sp::Alignment::CenterRight)
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->setAttribute("margin", "0, 10, 0, 0");

    server_port = new GuiTextEntry(row, "SERVER_PORT", string(DEFAULT_SERVER_PORT));
    server_port->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(server_port, "SERVER_PORT_TIP", tr("tooltips", "Set the network port for the server. Default is 35666.")))->setWidth();

    // Server info section.
    (new GuiLabel(column, "INFO_LABEL", tr("server_creation", "Server information")))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 10");

    // Reverse proxy server IP row.
    string reverse_proxy_value = PreferencesManager::get("serverproxy");
    GuiPanel* server_proxy_panel = new GuiPanel(column, "SERVERPROXY_MESSAGE_BOX");
    server_proxy_panel
        ->setSize(GuiElement::GuiSizeMax, 80.0f)
        ->setVisible(reverse_proxy_value != "");
    // Serverproxy (reverse proxy) is directly configured as a preference.
    (new GuiLabel(server_proxy_panel, "PROXY_LABEL", tr("server_creation", "Server configured to connect to reverse proxy at ")))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    string proxy_ips;
    string sep = "";
    for (auto proxy_ip : reverse_proxy_value.split(":"))
    {
        proxy_ips = proxy_ips + sep + "[" + proxy_ip + "]";
        sep = ",";
    }
    (new GuiLabel(server_proxy_panel, "PROXY_IPS", proxy_ips))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setPosition(0.0f, 30.0f);

    // Server IP row.
    row = new GuiElement(column, "");
    row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "horizontal");

    (new GuiLabel(row, "SERVER_IP_LABEL", tr("server_creation", "Server IPs:\n(click to copy)")))
        ->setAlignment(sp::Alignment::TopRight)
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->setAttribute("margin", "0, 10, 0, 0");

    auto server_ips = new GuiListbox(row, "SERVER_IPS",
        [](int index, string value)
        {
            // Copy the IP to the clipboard.
            Clipboard::setClipboard(value);
        }
    );
    server_ips
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("margin", "0, 0, 0, 40");
    (new GuiTextTooltip(server_ips, "SERVER_IPS_TIP", tr("tooltips", "Click an IP address to copy it to the clipboard for sharing.")))->setWidth();

    for (auto addr_str : sp::io::network::Address::getLocalAddress().getHumanReadable())
    {
        if (addr_str == "::1" || addr_str == "127.0.0.1") continue;
        server_ips->addEntry(addr_str, addr_str);
    }

    // Bottom buttons.
    row = new GuiElement(container, "");
    row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("layout", "horizontal");

    // Close server button.
    auto* cancel_server = new GuiButton(row, "CANCEL_SERVER", tr("server_creation", "Cancel server"),
        [this]()
        {
            destroy();
            returnToMainMenu(getRenderLayer());
        }
    );
    cancel_server->setSize(250.0f, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(cancel_server, "CANCEL_SERVER_TIP", tr("tooltips", "Cancel and return to the main menu without starting a server.")))->setWidth();

    auto* error_info = new GuiLabel(row, "ERROR_MESSAGE", "");
    error_info
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Start server button.
    auto* start_server = new GuiButton(row, "START_SERVER", tr("server_creation", "Start server"),
        [this, error_info]()
        {
            int port = server_port->getText().toInt();
            const PortCheck port_check = checkPort(port, "[servercreation]", PORT_RANGE_MIN, PORT_RANGE_MAX);
            if (port_check != PortCheck::Valid)
            {
                if (port_check == PortCheck::UnsetOrInvalid)
                    LOG(Debug, "[servercreation] Server port is not set or not an integer; using default port " + string(DEFAULT_SERVER_PORT));
                else
                    LOG(Warning, "[servercreation] Server port " + string(port) + " is outside of the valid range (" + string(PORT_RANGE_MIN) + " to " + string(PORT_RANGE_MAX) + "); using default port " + string(DEFAULT_SERVER_PORT));
                port = DEFAULT_SERVER_PORT;
            }
            new EpsilonServer(port);

            if (game_server.isAlive()) error_info->setText("");
            else
            {
                error_info->setText(tr("server_creation", "Failed to start server, port {port} might be in use").format({{"port", string(port)}}));
                LOG(Error, "[servercreation] Failed to start server, port " + string(port) + " might be in use.");
                return;
            }

            game_server->setServerName(server_name->getText());
            game_server->setPassword(server_password->getText().upper());
            gameGlobalInfo->gm_control_code = gm_password->getText().upper();

            if (server_visibility->getValue())
            {
                game_server->registerOnMasterServer(PreferencesManager::get("registry_registration_url", DEFAULT_REGISTRY));
                new ServerSetupMasterServerRegistrationScreen();
            }
            else new ServerScenarioSelectionScreen();

            destroy();
        }
    );
    start_server->setSize(250.0f, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(start_server, "START_SERVER_TIP", tr("tooltips", "Start the server with the configured settings and select a scenario.")))->setWidth();
}

ServerSetupMasterServerRegistrationScreen::ServerSetupMasterServerRegistrationScreen()
{
    // Draw background elements.
    new GuiOverlay(this, "", GuiTheme::getColor("background"));
    (new GuiOverlay(this, "", glm::u8vec4{255, 255, 255, 255}))
        ->setTextureTiledThemed("background.crosses");

    info_label = new GuiLabel(this, "INFO", "");
    info_label->setPosition(0.0f, 0.0f, sp::Alignment::Center);

    auto* row = new GuiElement(this, "");
    row
        ->setPosition(0.0f, -50.0f, sp::Alignment::BottomCenter)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("padding", "50, 0");
    row
        ->setAttribute("layout", "horizontal");

    auto* close_registration = new GuiButton(row, "CLOSE_SERVER", tr("server_creation", "Close"),
        [this]()
        {
            disconnectFromServer();
            new ServerSetupScreen();
            destroy();
        }
    );
    close_registration->setSize(250.0f, GuiElement::GuiSizeMax);

    (new GuiTextTooltip(close_registration, "CLOSE_REGISTRATION_TIP", tr("tooltips", "Cancel master server registration and return to server setup.")))->setWidth();

    (new GuiElement(row, "SPACER"))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Continue button.
    continue_button = new GuiButton(row, "CONTINUE", tr("server_creation", "Continue"),
        [this]()
        {
            new ServerScenarioSelectionScreen();
            destroy();
        }
    );
    continue_button->setSize(250.0f, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(continue_button, "CONTINUE_REGISTRATION_TIP", tr("tooltips", "Proceed to scenario selection after master server registration.")))->setWidth();
}

void ServerSetupMasterServerRegistrationScreen::update(float delta)
{
    switch (game_server->getMasterServerState())
    {
    case GameServer::MasterServerState::Disabled:
        info_label->setText("Not connecting to master server?");
        continue_button->enable();
        break;
    case GameServer::MasterServerState::Registering:
        info_label->setText("Connecting to master server");
        continue_button->disable();
        break;
    case GameServer::MasterServerState::Success:
        info_label->setText("Master server connection successful");
        continue_button->enable();
        break;
    case GameServer::MasterServerState::FailedToReachMasterServer:
        info_label->setText("Failed to reach the master server");
        continue_button->disable();
        break;
    case GameServer::MasterServerState::FailedPortForwarding:
        info_label->setText("Port forwarding check failed");
        continue_button->disable();
        break;
    }
}

ServerScenarioSelectionScreen::ServerScenarioSelectionScreen()
{
    // Draw background elements.
    new GuiOverlay(this, "", GuiTheme::getColor("background"));
    (new GuiOverlay(this, "", glm::u8vec4{255, 255, 255, 255}))
        ->setTextureTiledThemed("background.crosses");

    // Layout elements.
    GuiElement* container = new GuiElement(this, "");
    container
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("padding", "50");
    container
        ->setAttribute("layout", "vertical");

    (new GuiLabel(container, "HEADER", tr("title", "Select scenario")))
        ->addBackground()
        ->setSize(250.0f, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 20");

    GuiElement* columns = new GuiElement(container, "");
    columns
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "horizontal");

    GuiElement* left = new GuiElement(columns, "LEFT_COLUMN");
    left
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");

    GuiElement* middle = new GuiElement(columns, "MIDDLE_COLUMN");
    middle
        ->setSize(350.0f, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");
    middle
        ->setAttribute("margin", "20, 0");

    GuiElement* right = new GuiElement(columns, "RIGHT_COLUMN");
    right
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");

    // Scenario categories.
    (new GuiLabel(left, "CATEGORY_LABEL", tr("scenario_selection", "Category")))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 10");

    category_list = new GuiListbox(left, "SCENARIO_CATEGORY",
        [this](int index, string value)
        {
            loadScenarioList(value);
        }
    );
    category_list->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(category_list, "SCENARIO_CATEGORY_TIP", tr("tooltips", "Filter the scenario list by category.")))->setWidth();

    // Scenario list.
    (new GuiLabel(middle, "LIST_LABEL", tr("scenario_selection", "Scenario")))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 10");

    scenario_list = new GuiListbox(middle, "SCENARIO_LIST",
        [this](int index, string value)
        {
            ScenarioInfo info(value);
            description_text->setText(info.description);
            start_button
                ->setText(info.settings.empty()
                    ? tr("scenario_selection", "Start scenario")
                    : tr("scenario_selection", "Configure scenario")
                )
                ->enable();
        }
    );
    scenario_list->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(scenario_list, "SCENARIO_LIST_TIP", tr("tooltips", "Select a scenario to host. Its description appears on the right.")))->setWidth();

    // Scenario description.
    (new GuiLabel(right, "DESCRIPTION_LABEL", tr("scenario_selection", "Description")))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 10");

    description_text = new GuiScrollFormattedText(right, "SCENARIO_DESCRIPTION", tr("scenario_selection", "Select a scenario..."));
    description_text->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    for (const auto& category : ScenarioInfo::getCategories())
        category_list->addEntry(tr("category", category), category);

    // Bottom buttons.
    GuiElement* row = new GuiElement(container, "");
    row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 50, 0");
    row
        ->setAttribute("layout", "horizontal");

    // Close server button.
    auto* close_server = new GuiButton(row, "CLOSE_SERVER", tr("scenario_selection", "Close server"),
        [this]()
        {
            destroy();
            disconnectFromServer();
            new ServerSetupScreen();
        }
    );
    close_server->setSize(250.0f, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(close_server, "CLOSE_SERVER_TIP", tr("tooltips", "Stop the server and return to the server setup screen.")))->setWidth();

    (new GuiElement(row, "SPACER"))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Start server button.
    start_button = new GuiButton(row, "START_SCENARIO", tr("scenario_selection", "Start scenario"),
        [this]()
        {
            if (scenario_list->getSelectionIndex() == -1) return;

            auto filename = scenario_list->getEntryValue(scenario_list->getSelectionIndex());
            ScenarioInfo info(filename);

            if (info.settings.empty())
            {
                // Start the selected scenario.
                gameGlobalInfo->scenario = info.name;
                gameGlobalInfo->startScenario(filename);

                // Destroy this screen and move on to ship selection.
                destroy();
                returnToShipSelection(getRenderLayer());
            }
            else
            {
                new ServerScenarioOptionsScreen(filename);
                destroy();
            }
        }
    );
    start_button
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->disable();
    (new GuiTextTooltip(start_button, "START_SCENARIO_TIP", tr("tooltips", "Begin the selected scenario and proceed to ship selection.")))->setWidth();

    // Select the previously selected scenario.
    for (const auto& info : ScenarioInfo::getScenarios())
    {
        if (info.name == gameGlobalInfo->scenario)
        {
            for (int n = 0; n < category_list->entryCount(); n++)
            {
                if (info.hasCategory(category_list->getEntryValue(n)))
                {
                    category_list->setSelectionIndex(n);
                    category_list->scrollTo(n);
                    loadScenarioList(category_list->getEntryValue(n));
                    break;
                }
            }
            for (int n = 0; n < scenario_list->entryCount(); n++)
            {
                if (info.filename == scenario_list->getEntryValue(n))
                {
                    scenario_list->setSelectionIndex(n);
                    scenario_list->scrollTo(n);
                    description_text->setText(info.description);
                    start_button
                        ->setText(info.settings.empty()
                            ? tr("scenario_selection", "Start scenario")
                            : tr("scenario_selection", "Configure scenario")
                        )
                        ->enable();
                    break;
                }
            }
        }
    }

    gameGlobalInfo->reset();
    gameGlobalInfo->scenario_settings.clear();
}

void ServerScenarioSelectionScreen::loadScenarioList(const string& category)
{
    scenario_list
        ->setSelectionIndex(-1)
        ->setOptions({});

    for (const auto& info : ScenarioInfo::getScenarios(category))
        scenario_list->addEntry(info.name, info.filename);

    start_button
        ->setText(tr("scenario_selection", "Start scenario"))
        ->disable();
    description_text->setText(tr("scenario_selection", "Select a scenario..."));
}

ServerScenarioOptionsScreen::ServerScenarioOptionsScreen(string filename)
{
    ScenarioInfo info(filename);
    scenario_settings = {};

    // Background elements.
    new GuiOverlay(this, "", GuiTheme::getColor("background"));
    (new GuiOverlay(this, "", glm::u8vec4{255, 255, 255, 255}))
        ->setTextureTiledThemed("background.crosses");

    // Layout elements.
    GuiElement* container = new GuiElement(this, "");
    container
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("padding", "50");
    container
        ->setAttribute("layout", "vertical");

    (new GuiLabel(container, "HEADER", tr("title", "Configure scenario")))
        ->addBackground()
        ->setSize(250.0f, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 0, 20");

    GuiElement* columns = new GuiElement(container, "");
    columns
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "horizontal");

    // Scenario options.
    GuiElement* option_container = nullptr;
    int count = 0;
    // Allow wider columns if there are fewer than 5 options.
    float column_width = static_cast<int>(info.settings.size()) < 5
        ? 450.0f
        : 300.0f;

    // Left centering spacer for dynamic-width column.
    (new GuiElement(columns, ""))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Add an item per option, in up to 2 rows of 3 columns.
    for (auto& setting : info.settings)
    {
        // Break columns at two options.
        if (!option_container || count == 2)
        {
            option_container = new GuiElement(columns, "");
            option_container
                ->setSize(column_width, GuiElement::GuiSizeMax)
                ->setAttribute("layout", "vertical");
            // Add margin to columns after the first.
            if (count == 2)
                option_container->setAttribute("margin", "20, 0, 0, 0");

            count = 0;
        }

        // Option name.
        (new GuiLabel(option_container, "", setting.key_localized))
            ->addBackground()
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
            ->setAttribute("margin", "0, 0, 0, 10");

        // Option value selector.
        GuiSelector* selector = new GuiSelector(option_container, "",
            [this, info, setting](int index, string value)
            {
                this->scenario_settings[setting.key] = value;
                for (auto& option : setting.options)
                {
                    if (option.value == value)
                        description_per_setting[setting.key]->setText(option.description);
                }

                start_button->setEnable(this->scenario_settings.size() >= info.settings.size());
            }
        );
        selector->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

        for (auto& option : setting.options)
        {
            selector->addEntry(option.value_localized, option.value);
            if (option.value == setting.default_option)
            {
                selector->setSelectionIndex(selector->entryCount() - 1);
                this->scenario_settings[setting.key] = option.value;
            }
        }

        // Option description.
        GuiScrollFormattedText* description = new GuiScrollFormattedText(option_container, "", setting.description);
        description->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
        // Add margin to bottom of first row.
        if (count == 0) description->setAttribute("margin", "0, 0, 0, 20");
        description_per_setting[setting.key] = description;

        count++;
    }

    // Right centering spacer for dynamic-width column.
    (new GuiElement(columns, ""))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Bottom buttons.
    GuiElement* row = new GuiElement(container, "");
    row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("margin", "0, 0, 50, 0");
    row
        ->setAttribute("layout", "horizontal");

    // Back button.
    auto* back_options = new GuiButton(row, "BACK", tr("scenario_options", "Back"),
        [this]()
        {
            new ServerScenarioSelectionScreen();
            destroy();
        }
    );
    back_options->setSize(250.0f, GuiElement::GuiSizeMax);
    (new GuiTextTooltip(back_options, "BACK_OPTIONS_TIP", tr("tooltips", "Return to the scenario selection screen without starting.")))->setWidth();

    (new GuiElement(row, "SPACER"))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Start server button.
    start_button = new GuiButton(row, "START_SCENARIO", tr("scenario_options", "Start scenario"),
        [this, info, filename]()
        {
            // Start the selected scenario.
            gameGlobalInfo->scenario = info.name;
            gameGlobalInfo->startScenario(filename, this->scenario_settings);

            // Destroy this screen and move on to ship selection.
            destroy();
            returnToShipSelection(getRenderLayer());
        }
    );
    start_button
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->setEnable(scenario_settings.size() >= info.settings.size());
    (new GuiTextTooltip(start_button, "START_CONFIGURED_SCENARIO_TIP", tr("tooltips", "Begin the scenario with the configured options.")))->setWidth();
}
