#include "autoConnectScreen.h"
#include "i18n.h"
#include "main.h"
#include "preferenceManager.h"
#include "epsilonServer.h"
#include "gameGlobalInfo.h"
#include "playerInfo.h"
#include "multiplayer_client.h"
#include "multiplayer_server_scanner.h"
#include "config.h"
#include "ecs/query.h"

#include "components/faction.h"
#include "components/name.h"

#include "screens/windowScreen.h"

#include "gui/gui2_label.h"

namespace
{
// Set auto-reconnect delay constants.
constexpr float RETRY_BASE_DELAY = 2.0f;
constexpr float RETRY_MAX_DELAY = 10.0f;
}

AutoConnectScreen::AutoConnectScreen(std::vector<AutoConnectPosition> positions, bool control_main_screen, string ship_filter)
: positions(positions), control_main_screen(control_main_screen)
{
    if (positions.size() < 1) positions = {AutoConnectPosition("helms")};

    if (!game_client) startScanning();

    status_label = new GuiLabel(this, "STATUS", tr("autoconnect-client-scanning", "Searching for server..."), 50.0f);
    status_label
        ->setPosition(0.0f, 300.0f, sp::Alignment::TopCenter)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    (new GuiLabel(this, "POSITION", positions[0].describe(), 50.0f))
        ->setPosition(0.0f, 400.0f, sp::Alignment::TopCenter)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    for (string filter : ship_filter.split(";"))
    {
        std::vector<string> key_value = filter.split("=", 1);
        string key = key_value[0].strip().lower();
        if (key.length() < 1) continue;

        if (key_value.size() == 1)
            ship_filters[key] = "1";
        else if (key_value.size() == 2)
            ship_filters[key] = key_value[1].strip();
        LOG(Info, "[autoconnect] Auto connect filter: ", key, " = ", ship_filters[key]);
    }

    if (PreferencesManager::get("instance_name") != "")
    {
        (new GuiLabel(this, "", PreferencesManager::get("instance_name"), 25.0f))
            ->setAlignment(sp::Alignment::CenterLeft)
            ->setPosition(20.0f, 20.0f, sp::Alignment::TopLeft)
            ->setSize(GuiElement::GuiSizeMax, 18.0f);
    }
}

AutoConnectScreen::~AutoConnectScreen()
{
    if (scanner) scanner->destroy();
}

void AutoConnectScreen::startScanning()
{
    scanner = new ServerScanner(VERSION_NUMBER);
    scanner->scanLocalNetwork(true);
}

void AutoConnectScreen::connectDirectly()
{
    string autoconnect_address = PreferencesManager::get("autoconnect_address", "");

    // Set autoconnect_port. If autoconnect_address specifies a port,
    // use that. Otherwise, use DEFAULT_SERVER_PORT.
    autoconnect_address = autoconnect_address.strip();
    int autoconnect_port = DEFAULT_SERVER_PORT;

    if (autoconnect_address.find(":") != -1)
    {
        autoconnect_port = autoconnect_address.substr(autoconnect_address.find(":") + 1).toInt();
        autoconnect_address = autoconnect_address.substr(0, autoconnect_address.find(":"));

        const PortCheck port_check = checkPort(autoconnect_port, "[autoconnect]", PORT_RANGE_MIN, PORT_RANGE_MAX);
        if (port_check != PortCheck::Valid)
        {
            if (port_check == PortCheck::UnsetOrInvalid)
                LOG(Debug, "[autoconnect] autoconnect port is not set or not an integer; using default port " + string(DEFAULT_SERVER_PORT));
            else
                LOG(Warning, "[autoconnect] autoconnect port " + string(autoconnect_port) + " is outside of the valid range (" + string(PORT_RANGE_MIN) + " to " + string(PORT_RANGE_MAX) + "); using default port " + string(DEFAULT_SERVER_PORT));
            autoconnect_port = DEFAULT_SERVER_PORT;
        }
    }

    LOG(Info, "[autoconnect] Connecting to server at " + autoconnect_address + ":" + string(autoconnect_port));
    status_label->setText(tr("autoconnect-client-scanning", "Using autoconnect server {address}:{port}").format({
        {"address", autoconnect_address},
        {"port", string(autoconnect_port)}
    }));
    connect_to_address = autoconnect_address;
    connect_to_port = autoconnect_port;
    tried_password = false;
    new GameClient(VERSION_NUMBER, connect_to_address, connect_to_port);
    if (scanner)
    {
        scanner->destroy();
        scanner = nullptr;
    }
}

void AutoConnectScreen::scheduleRetry()
{
    retry_attempts++;
    float delay = RETRY_BASE_DELAY;
    for (int i = 1; i < retry_attempts && delay < RETRY_MAX_DELAY; i++)
        delay += 1.0f;
    if (delay > RETRY_MAX_DELAY) delay = RETRY_MAX_DELAY;

    retry_timer.start(delay);
    LOG(Warning, "[autoconnect] Connection failed; retrying in ", delay, " seconds");
    status_label->setText(tr("autoconnect-client-scanning", "Searching for server..."));
}

void AutoConnectScreen::update(float delta)
{
    if (retry_timer.isRunning())
    {
        if (!retry_timer.isExpired()) return;
        retry_timer.stop();

        if (PreferencesManager::get("autoconnect_address", "").empty())
            startScanning();
        else connectDirectly();
        return;
    }

    if (scanner)
    {
        if (!PreferencesManager::get("autoconnect_address", "").empty())
        {
            connectDirectly();
            return;
        }

        std::vector<ServerScanner::ServerInfo> serverList = scanner->getServerList();
        auto name_filter = PreferencesManager::get("autoconnect_servername", "");
        for (auto server : serverList) {
            if (name_filter != "" && name_filter != server.name) continue;

            status_label->setText(tr("autoconnect-client-scanning", "Found server {name}").format({{"name", server.name}}));
            connect_to_address = server.address;
            connect_to_port = DEFAULT_SERVER_PORT;
            tried_password = false;
            new GameClient(VERSION_NUMBER, connect_to_address, connect_to_port);
            scanner->destroy();
            scanner = nullptr;
            return;
        }

        status_label->setText(tr("autoconnect-client-scanning", "Searching for server..."));
    }
    else if (game_client)
    {
        switch (game_client->getStatus())
        {
        case GameClient::Connecting:
        case GameClient::Authenticating:
            if (!connect_to_address.getHumanReadable().empty())
                status_label->setText(tr("autoconnect-client-connecting", "Connecting: {address}").format({{"address", connect_to_address.getHumanReadable()[0]}}));
            else
                status_label->setText(tr("autoconnect-client-connecting", "Connecting..."));
            break;
        case GameClient::WaitingForPassword:
            if (!tried_password) {
                auto password = PreferencesManager::get("autoconnect_password");
                if (password != "")
                {
                    game_client->sendPassword(password.upper());
                    tried_password = true;
                    return;
                }
            }
            // If we don't have a password or we already tried it and it didn't
            // work, fall through.
            [[fallthrough]];
        case GameClient::Disconnected:
            disconnectFromServer();
            scheduleRetry();
            break;
        case GameClient::Connected:
            retry_attempts = 0;
            if (game_client->getClientId() > 0)
            {
                foreach (PlayerInfo, i, player_info_list)
                {
                    if (i->client_id == game_client->getClientId())
                        my_player_info = i;
                }

                if (my_player_info && gameGlobalInfo)
                {
                    my_player_info->commandSetName(PreferencesManager::get("username"));
                    if (!connect_to_address.getHumanReadable().empty())
                        status_label->setText(tr("autoconnect-client-connected", "Waiting for ship on {address}...").format({{"address", connect_to_address.getHumanReadable()[0]}}));
                    else
                        status_label->setText(tr("autoconnect-client-connected", "Waiting for ship..."));

                    if (!my_spaceship)
                    {
                        for (auto [entity, pc] : sp::ecs::Query<PlayerControl>())
                        {
                            if (isValidShip(entity))
                            {
                                connectToShip(entity);
                                break;
                            }
                        }
                    }
                    else
                    {
                        if (my_spaceship == my_player_info->ship)
                        {
                            destroy();
                            for (unsigned idx = 0; idx < positions.size() && idx < window_render_layers.size(); idx++)
                            {
                                auto pos = positions[idx];
                                auto layer = window_render_layers[idx];

                                if (pos.is_ship_window)
                                {
                                    // TODO currently all ship windows share one angle
                                    uint8_t window_flags = PreferencesManager::get("ship_window_flags", "1").toInt();
                                    new WindowScreen(layer, static_cast<float>(pos.ship_window_angle), window_flags);
                                }
                                else
                                    my_player_info->spawnUI(idx, layer);
                            }
                        }
                    }
                }
                else
                    status_label->setText(tr("autoconnect-client-connected", "Connected, waiting for game data..."));
            }
            break;
        }
    }
}

bool AutoConnectScreen::isValidShip(sp::ecs::Entity ship)
{
    if (!ship) return false;

    for (auto it : ship_filters)
    {
        if (it.first == "solo")
        {
            int crew_at_position = 0;
            foreach (PlayerInfo, i, player_info_list)
            {
                if (i->ship == ship)
                {
                    for (auto position : positions)
                    {
                        for (auto crew_position : position.crew_positions)
                        {
                            if (i->hasPosition(crew_position))
                                crew_at_position++;
                        }
                    }
                }
            }
            if (crew_at_position > 0) return false;
        }
        else if (it.first == "faction")
        {
            if (&Faction::getInfo(ship) != FactionInfo::find(it.second))
                return false;
        }
        else if (it.first == "callsign")
        {
            auto cs = ship.getComponent<CallSign>();
            if (!cs || cs->callsign.lower() != it.second.lower())
                return false;
        }
        else if (it.first == "type")
        {
            auto tn = ship.getComponent<TypeName>();
            if (!tn || tn->type_name.lower() != it.second.lower())
                return false;
        }
        else
            LOG(Warning, "[autoconnect] Unknown ship filter: ", it.first, " = ", it.second);
    }

    return true;
}

void AutoConnectScreen::connectToShip(sp::ecs::Entity ship)
{
    int idx = 0;
    for (auto pos : positions)
    {
        for (auto crew_position : pos.crew_positions)
            my_player_info->commandSetCrewPosition(idx, crew_position, true);

        my_player_info->commandSetMainScreenControl(idx, control_main_screen);

        if (pos.is_main_screen)
            my_player_info->commandSetMainScreen(idx, true);

        idx++;
    }

    my_player_info->commandSetShip(ship);
}

AutoConnectPosition::AutoConnectPosition(string value)
{
    for (auto part : value.split(","))
    {
        CrewPosition crew_position;
        auto parse_result = tryParseCrewPosition(part);
        if (parse_result.has_value()) crew_position = *parse_result;
        else
        {
            auto pos = part.toInt();
            if (!pos)
            {
                LOG(Error, "[autoconnect] Unknown crew position ", part);
                continue;
            }

            if (pos >= 1000 && pos <= 1360)
            {
                is_ship_window = true;
                ship_window_angle = pos - 1000;
                continue;
            }

            // Shift for legacy compatibility
            pos -= 1;
            if (pos < 0) pos = 0;
            if (pos > static_cast<int>(CrewPosition::MAX)) pos = static_cast<int>(CrewPosition::MAX);
            crew_position = CrewPosition(pos);
        }

        if (crew_position == CrewPosition::MAX) is_main_screen = true;
        else crew_positions.add(crew_position);
    }
}

string AutoConnectPosition::describe()
{
    if (is_ship_window) return tr("Ship window");
    if (is_main_screen) return tr("Main screen");
    for (auto pos : crew_positions) return getCrewPositionName(pos);

    return tr("autoconnect-position", "None");
}
