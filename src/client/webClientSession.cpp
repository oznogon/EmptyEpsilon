#include "webClientSession.h"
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
#include "ecs/query.h"
#include "io/network/address.h"
#include "io/network/websocketStreamSocket.h"

#include "menus/shipSelectionScreen.h"

#include "components/name.h"
#include "components/player.h"

#include <cmath>

namespace
{
// Set local re-connection timeouts.
constexpr float CONNECT_TIMEOUT_SECONDS = 15.0f;
constexpr float RECONNECT_BASE_DELAY_SECONDS = 3.0f;
constexpr float RECONNECT_MAX_DELAY_SECONDS = 10.0f;

string shipLabel(sp::ecs::Entity entity)
{
    if (auto call_sign = entity.getComponent<CallSign>())
        return call_sign->callsign;

    return entity.toString();
}
} // namespace

WebClientSession* WebClientSession::active = nullptr;

WebClientSession::WebClientSession(string host, int port, string crew_position, string ship_filter, bool manage_ui)
: host(std::move(host)), port(port), preferred_position(std::move(crew_position)), preferred_ship(std::move(ship_filter)),
  manage_ui(manage_ui), server_url(PreferencesManager::get("server_url"))
{
    locked_to_crew = shouldLockToCrew();
    if (manage_ui) active = this;
    startConnection();
}

WebClientSession::~WebClientSession()
{
    destroyActiveScreen();
    hideStatus();
    if (active == this) active = nullptr;
}

WebClientSession* WebClientSession::getActive()
{
    return active;
}

bool WebClientSession::shouldLockToCrew() const
{
    return !PreferencesManager::get("autoconnect").empty()
        || PreferencesManager::get("autoselect") == "1";
}

void WebClientSession::startConnection()
{
    claimed_ship = false;
    selected_position = false;
    announced_connected = false;
    ship_wait_started = false;
    failed = false;
    reconnecting = false;
    password_attempted = false;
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

void WebClientSession::resetSession()
{
    // Tear down the replicated UI before the world disappears, exactly like a
    // native screen returning to the autoconnect owner. The reconnect timer
    // then recreates the appropriate screen after the next successful join.
    destroyActiveScreen();
    disconnectFromServer();
    my_player_info = nullptr;
    gui_ready_logged = false;
    screen_created = false;
    reconnect_attempts++;

    float delay = RECONNECT_BASE_DELAY_SECONDS;
    for (int i = 1; i < reconnect_attempts && delay < RECONNECT_MAX_DELAY_SECONDS; ++i)
        delay += 1.0f;
    if (delay > RECONNECT_MAX_DELAY_SECONDS)
        delay = RECONNECT_MAX_DELAY_SECONDS;

    reconnect_timer.start(delay);
    reconnecting = true;
    showStatus(tr("Connecting") + "...");
    LOG(Warning, "[client] Disconnected. Reconnection attempt ", reconnect_attempts, " in ", delay, " seconds.");
}

bool WebClientSession::isConnected() const
{
    return game_client && game_client->getStatus() == GameClient::Connected;
}

void WebClientSession::destroyActiveScreen()
{
    if (active_screen.isAlive()) active_screen->destroy();
    active_screen = nullptr;
    active_requires_ship = false;
}

void WebClientSession::manageScreen(GuiCanvas* screen, bool requires_ship)
{
    if (!manage_ui || !screen) return;
    if (active_screen.isAlive() && *active_screen == screen) return;

    destroyActiveScreen();
    active_screen = screen;
    active_requires_ship = requires_ship;
    screen_created = true;
    hideStatus();

    if (requires_ship && !gui_ready_logged)
    {
        gui_ready_logged = true;
        LOG(Info, "[client] GUI ready");
        if (my_player_info)
            LOG(Info, "[client] Crew screen created for ", shipLabel(my_player_info->ship), " position=", crewPositionToString(selected_crew_position));
    }
}

void WebClientSession::spawnCrewScreenIfReady()
{
    if (!manage_ui || !locked_to_crew) return;
    if (!my_player_info || !my_player_info->ship || !selected_position) return;
    if (active_screen.isAlive() && active_requires_ship) return;

    // Wait until the server has replicated the selected crew position.
    // spawnUI builds the crew tabs from this mask.
    if (!my_player_info->hasPosition(selected_crew_position)) return;

    GuiCanvas* screen = my_player_info->spawnUI(0, defaultRenderLayer);
    if (!screen) return;

    manageScreen(screen, true);
}

void WebClientSession::showShipSelection()
{
    if (!manage_ui || locked_to_crew) return;

    destroyActiveScreen();

    auto* screen = new ShipSelectionScreen(
        [this](GuiCanvas* crew_screen) { manageScreen(crew_screen, true); }
    );
    manageScreen(screen, false);
}

void WebClientSession::returnToMainMenu()
{
    if (!manage_ui) return;

    // The browser client has no main menu. If still connected this is a
    // screen-level "back" action to restore ship selection, or the locked crew
    // screen. If the connection is gone, return to the persistent reconnect
    // owner (status screen) and let it reconnect.
    if (game_client && game_client->getStatus() == GameClient::Connected)
    {
        if (!locked_to_crew) showShipSelection();
        else spawnCrewScreenIfReady();

        return;
    }
    resetSession();
}

void WebClientSession::showStatus(const string& message)
{
    if (!manage_ui) return;

    if (!status_screen) status_screen = new ClientStatusScreen(message);
    else status_screen->setMessage(message);

    if (status_message != message)
    {
        status_message = message;
        LOG(Info, "[client] Client status: ", status_message);
    }
}

void WebClientSession::hideStatus()
{
    if (status_screen) status_screen->destroy();
    status_screen = nullptr;
    status_message.clear();
}

void WebClientSession::update(float /*delta*/)
{
    if (failed) return;

    if (reconnecting)
    {
        if (reconnect_timer.isExpired()) startConnection();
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
        showStatus(tr("Connecting") + "...");
        if (connect_timer.get() > CONNECT_TIMEOUT_SECONDS)
        {
            last_error = "connection timed out";
            LOG(Error, "[client] Connection timed out after ", CONNECT_TIMEOUT_SECONDS, " seconds");
            resetSession();
        }
        return;
    case GameClient::WaitingForPassword:
        if (!password_attempted)
        {
            const string password = PreferencesManager::get("server_password");
            if (!password.empty())
            {
                password_attempted = true;
                showStatus(tr("Connecting") + "...");
                game_client->sendPassword(password.upper());
            }
            else
            {
                failed = true;
                last_error = "password-required";
                showStatus("Server password required. Relaunch from the launcher and enter it.");
            }
        }
        else
        {
            failed = true;
            last_error = "bad-credentials";
            showStatus("Server password rejected. Check the password and relaunch.");
        }
        return;
    case GameClient::Disconnected:
        destroyActiveScreen();
        switch (game_client->getDisconnectReason())
        {
        case GameClient::DisconnectReason::VersionMismatch:
            failed = true;
            last_error = "version-mismatch";
            showStatus("Connection failed: version mismatch");
            LOG(Error, "[client] Version mismatch, not reconnecting.");
            return;
        case GameClient::DisconnectReason::BadCredentials:
            failed = true;
            last_error = "bad-credentials";
            showStatus("Connection failed: bad credentials");
            LOG(Error, "[client] Bad credentials, not reconnecting.");
            return;
        case GameClient::DisconnectReason::Unknown:
            failed = true;
            last_error = "unknown-disconnect";
            showStatus("Connection failed: unknown error");
            LOG(Error, "[client] Unknown disconnection issue, not reconnecting.");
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
        LOG(Info, "[client] Connected, client_id=", game_client->getClientId());
        my_player_info->commandSetName(PreferencesManager::get("username"));
    }

    if (manage_ui)
    {
        if (!locked_to_crew)
        {
            // Manual ship/crew selection flow. The selection screen spawns the
            // crew screen and reports it back through manageScreen().
            if (active_requires_ship && !my_player_info->ship)
            {
                LOG(Warning, "[client] Ship lost; reconnecting");
                resetSession();
                return;
            }
            if (!screen_created) showShipSelection();
            return;
        }

        // Locked/autoconnect flow: claim a ship, select the requested crew
        // position, then spawn the crew screen. Mirrors AutoConnectScreen.
        if (active_requires_ship && selected_position && !my_player_info->ship)
        {
            LOG(Warning, "[client] Ship lost, reconnecting.");
            resetSession();
            return;
        }
    }

    // Plan A's DOM client provides its own ship/crew selection. When it asks
    // for manual selection, leave both choices to the bridge commands instead
    // of auto-claiming the first available ship.
    const bool manual_ship_selection = !manage_ui
        && PreferencesManager::get("manual_ship_selection") == "1";

    if (!manual_ship_selection && !my_player_info->ship && !claimed_ship)
    {
        if (!ship_wait_started)
        {
            ship_wait_started = true;
            ship_wait_timer.start(10.0f);
        }
        showStatus(tr("Waiting for ship..."));
        if (ship_wait_timer.isExpired())
        {
            last_error = "no-ship";
            showStatus("No matching player ship available. Reconnecting...");
            resetSession();
            return;
        }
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
            LOG(Info, "[client] ship=", shipLabel(chosen));
        }
        return;
    }

    if (!manual_ship_selection && my_player_info->ship && !selected_position)
    {
        selected_position = true;
        auto position = tryParseCrewPosition(preferred_position.empty() ? "helms" : preferred_position);
        if (!position)
        {
            LOG(Warning, "[client] Unknown crew position '", preferred_position, "', falling back to helms.");
            position = CrewPosition::helmsOfficer;
        }
        selected_crew_position = *position;
        my_player_info->commandSetCrewPosition(0, *position, true);
        LOG(Info, "[client] position=", crewPositionToString(*position));
    }

    if (manage_ui && locked_to_crew) spawnCrewScreenIfReady();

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
