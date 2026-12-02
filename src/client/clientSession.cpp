#include "clientSession.h"
#include "clientStatusScreen.h"
#include "client/webBridge.h"
#include "gui/gui2_canvas.h"

#include <i18n.h>
#include "config.h"
#include "engine.h"
#include "epsilonServer.h"
#include "logging.h"
#include "multiplayer_client.h"
#include "playerInfo.h"
#include "gameGlobalInfo.h"
#include "crewPosition.h"
#include "preferenceManager.h"
#include "components/name.h"
#include "components/player.h"
#include "ecs/query.h"
#include "io/network/address.h"
#include "io/network/websocketStreamSocket.h"

#include <cmath>

namespace
{
constexpr float CONNECT_TIMEOUT_SECONDS = 15.0f;

string shipLabel(sp::ecs::Entity entity)
{
    if (auto call_sign = entity.getComponent<CallSign>())
        return call_sign->callsign;
    return entity.toString();
}
} // namespace

ClientSession::ClientSession(string host, int port, string crew_position, string ship_filter, bool spawn_gui)
: host(std::move(host)), port(port), preferred_position(std::move(crew_position)), preferred_ship(std::move(ship_filter)),
  spawn_gui(spawn_gui), server_url(PreferencesManager::get("server_url"))
{
    startConnection();
}

ClientSession::~ClientSession()
{
    destroyGuiScreen();
    hideStatus();
}

void ClientSession::startConnection()
{
    claimed_ship = false;
    selected_position = false;
    announced_connected = false;
    failed = false;
    reconnecting = false;
    connect_timer.restart();
    showStatus(tr("Connecting") + "...");

    if (!server_url.empty())
    {
        LOG(Info, "[client] Connecting to WebSocket ", server_url);
        auto transport = std::make_unique<sp::io::network::WebsocketStreamSocket>(server_url);
        new GameClient(VERSION_NUMBER, std::move(transport));
    }
    else
    {
        LOG(Info, "[client] Connecting to ", host, ":", port);
        new GameClient(VERSION_NUMBER, sp::io::network::Address(host), port);
    }
}

void ClientSession::resetSession()
{
    // The GUI screen belongs to the replicated session, so tear it down before
    // the world disappears and recreate it after the next successful join.
    destroyGuiScreen();
    // Destroy the replicated world and connection; the next server session
    // will recreate them from scratch.
    disconnectFromServer();
    my_player_info = nullptr;
    gui_ready_logged = false;
    showStatus(tr("Connecting") + "...");
    reconnect_timer.start(3.0f);
    reconnecting = true;
    reconnect_attempts++;
    LOG(Warning, "[client] Disconnected; reconnect attempt ", reconnect_attempts, " in 3s");
}

bool ClientSession::isConnected() const
{
    return game_client && game_client->getStatus() == GameClient::Connected;
}

void ClientSession::ensureGuiScreen()
{
    if (!spawn_gui || gui_screen || !my_player_info || !my_player_info->ship || !selected_position)
        return;

    // Wait until the server has replicated the selected crew position;
    // spawnUI builds the crew tabs from this mask.
    if (!my_player_info->hasPosition(selected_crew_position))
        return;

    gui_screen = my_player_info->spawnUI(0, defaultRenderLayer);
    if (!gui_screen)
        return;
    hideStatus();
    if (!gui_ready_logged)
    {
        gui_ready_logged = true;
        LOG(Info, "[client] GUI_READY");
    }
    LOG(Info, "[client] Crew screen created for ", shipLabel(my_player_info->ship),
        " position=", crewPositionToString(selected_crew_position));
}

void ClientSession::destroyGuiScreen()
{
    if (gui_screen)
        gui_screen->destroy();
    gui_screen = nullptr;
}

void ClientSession::showStatus(const string& message)
{
    if (!spawn_gui)
        return;
    if (!status_screen)
        status_screen = new ClientStatusScreen(message);
    else
        status_screen->setMessage(message);
    if (status_message != message)
    {
        status_message = message;
        LOG(Info, "[client] CLIENT_STATUS ", status_message);
    }
}

void ClientSession::hideStatus()
{
    if (status_screen)
        status_screen->destroy();
    status_screen = nullptr;
    status_message.clear();
}

void ClientSession::update(float /*delta*/)
{
    if (failed)
        return;

    if (reconnecting)
    {
        if (reconnect_timer.isExpired())
            startConnection();
        return;
    }

    if (!game_client)
    {
        last_error = "no game client";
        resetSession();
        return;
    }

    switch (game_client->getStatus())
    {
    case GameClient::Connecting:
    case GameClient::Authenticating:
    case GameClient::WaitingForPassword:
        showStatus(tr("Connecting") + "...");
        if (connect_timer.get() > CONNECT_TIMEOUT_SECONDS)
        {
            last_error = "connection timed out";
            LOG(Error, "[client] Connection timed out after ", CONNECT_TIMEOUT_SECONDS, " seconds");
            resetSession();
        }
        return;
    case GameClient::Disconnected:
        destroyGuiScreen();
        switch (game_client->getDisconnectReason())
        {
        case GameClient::DisconnectReason::VersionMismatch:
            failed = true;
            last_error = "version-mismatch";
            showStatus("Connection failed: version mismatch");
            LOG(Error, "[client] Version mismatch; not reconnecting.");
            return;
        case GameClient::DisconnectReason::BadCredentials:
            failed = true;
            last_error = "bad-credentials";
            showStatus("Connection failed: bad credentials");
            LOG(Error, "[client] Bad credentials; not reconnecting.");
            return;
        case GameClient::DisconnectReason::Unknown:
            failed = true;
            last_error = "unknown-disconnect";
            showStatus("Connection failed: unknown error");
            LOG(Error, "[client] Unknown disconnect; not reconnecting.");
            return;
        default:
            last_error = "disconnected";
            LOG(Error, "[client] Disconnected from server");
            resetSession();
            return;
        }
    case GameClient::Connected:
        reconnect_attempts = 0;
        break;
    }

    if (!my_player_info)
    {
        const int32_t my_id = game_client->getClientId();
        foreach (PlayerInfo, info, player_info_list)
        {
            if (info->client_id == my_id)
            {
                my_player_info = info;
                break;
            }
        }
        if (!my_player_info)
        {
            showStatus(tr("Connected, waiting for game data..."));
            return;
        }
    }

    if (!announced_connected)
    {
        announced_connected = true;
        LOG(Info, "[client] CLIENT_CONNECTED client_id=", game_client->getClientId());
        my_player_info->commandSetName(PreferencesManager::get("username"));
    }

    if (!my_player_info->ship && !claimed_ship)
    {
        showStatus(tr("Waiting for ship..."));
        sp::ecs::Entity chosen;
        for (auto [entity, pc] : sp::ecs::Query<PlayerControl>())
        {
            (void)pc;
            if (preferred_ship.empty())
            {
                chosen = entity;
                break;
            }
            if (shipLabel(entity).lower().find(preferred_ship.lower()) != -1)
            {
                chosen = entity;
                break;
            }
        }
        if (chosen)
        {
            my_player_info->commandSetShip(chosen);
            claimed_ship = true;
            LOG(Info, "[client] CLIENT_SHIP ship=", shipLabel(chosen));
        }
        return;
    }

    // A destroyed ship invalidates the replicated entity. Browser clients
    // reconnect automatically instead of falling back to ship selection.
    if (selected_position && !my_player_info->ship)
    {
        LOG(Warning, "[client] Ship lost; reconnecting");
        resetSession();
        return;
    }

    if (my_player_info->ship && !selected_position)
    {
        selected_position = true;
        auto position = tryParseCrewPosition(preferred_position.empty() ? "helms" : preferred_position);
        if (!position)
        {
            LOG(Warning, "[client] Unknown crew position '", preferred_position, "', falling back to helms");
            position = CrewPosition::helmsOfficer;
        }
        selected_crew_position = *position;
        my_player_info->commandSetCrewPosition(0, *position, true);
        LOG(Info, "[client] CLIENT_POSITION position=", crewPositionToString(*position));
    }

    // The GUI is created only once the ship and crew position are selected, so
    // its first frame already has replicated components to read.
    ensureGuiScreen();

    if (selected_position && PreferencesManager::get("test_bridge") != "")
    {
        // Give the server a moment to replicate reactor/mount components
        // before snapshotting the bridge state.
        if (!bridge_dump_started)
        {
            bridge_dump_started = true;
            bridge_dump_timer.start(0.75f);
        }
        else if (bridge_dump_timer.isExpired())
        {
            LOG(Info, "[bridge] STATE ", ee_bridge_get_state());
            LOG(Info, "[bridge] CMD ", ee_bridge_send_command("{\"cmd\":\"impulse\",\"value\":0.5}"));
            LOG(Info, "[bridge] BADCMD ", ee_bridge_send_command("{\"cmd\":\"not_a_command\"}"));
            engine->shutdown();
        }
    }
}
