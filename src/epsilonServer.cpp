#include "epsilonServer.h"
#include "playerInfo.h"
#include "gameGlobalInfo.h"
#include "soundManager.h"
#include "multiplayer_client.h"
#include "preferenceManager.h"
#include "prometheusMetrics.h"
#include "GMActions.h"
#include "main.h"
#include "config.h"

#include <cstdlib>

EpsilonServer::EpsilonServer(int server_port)
: GameServer("Server", VERSION_NUMBER, server_port)
{
    if (!game_server.isAlive()) return;

#ifndef __EMSCRIPTEN__
    // Optional WebSocket endpoint for browser clients.
    const int websocket_port = PreferencesManager::get("websocket_port").toInt();
    const string websocket_origin = PreferencesManager::get("websocket_origin");
    const PortCheck websocket_check = checkPort(websocket_port, "[server]", PORT_RANGE_MIN, PORT_RANGE_MAX);
    if (websocket_check == PortCheck::Valid)
    {
        LOG(Info, "[server] WebSocket transport enabled at /ee on port ", websocket_port);
        if (!websocket_origin.empty())
            LOG(Info, "[server] WebSocket transport uses manually defined websocket_origin ", websocket_origin);
        startWebsocketListener(websocket_port, websocket_origin);
    }
    else if (websocket_check == PortCheck::UnsetOrInvalid)
        LOG(Debug, "[server] websocket_port is not set or not an integer; WebSocket transport not enabled.");
    else
        LOG(Warning, "[server] websocket_port ", string(websocket_port), " is outside of the valid range (", string(PORT_RANGE_MIN), " to ", string(PORT_RANGE_MAX), "); WebSocket transport not enabled.");
#endif

    const int metrics_port = PreferencesManager::get("metrics_server").toInt();
    const PortCheck metrics_check = checkPort(metrics_port, "[server]", PORT_RANGE_MIN, PORT_RANGE_MAX);
    if (metrics_check == PortCheck::Valid)
    {
        LOG(Info, "[server] Prometheus metrics endpoint enabled at /metrics on port ", metrics_port);
        new PrometheusMetricsServer(metrics_port);
        setCollectNetworkStats(true);
    }
    else if (metrics_check == PortCheck::UnsetOrInvalid)
        LOG(Debug, "[server] metrics_server is not set or not an integer; Prometheus metrics endpoint not enabled.");
    else
        LOG(Warning, "[server] metrics_server ", string(metrics_port), " is outside of the valid range (", string(PORT_RANGE_MIN), " to ", string(PORT_RANGE_MAX), "); Prometheus metrics endpoint not enabled.");

    new GameGlobalInfo();
    new GameMasterActions();
    PlayerInfo* info = new PlayerInfo();
    info->client_id = 0;
    my_player_info = info;
    engine->setGameSpeed(0.0f);

    for (auto proxy : PreferencesManager::get("serverproxy").split(":"))
        if (proxy != "") connectToProxy(sp::io::network::Address(proxy));
}

void EpsilonServer::onNewClient(int32_t client_id)
{
    LOG(Info, "[server] New client: ", client_id);

    // Assign the connected client's PlayerInfo.
    PlayerInfo* info = new PlayerInfo();
    info->client_id = client_id;
}

void EpsilonServer::onDisconnectClient(int32_t client_id)
{
    LOG(Info, "[server] Client left: ", client_id);

    // Destroy the disconnected client's PlayerInfo.
    foreach (PlayerInfo, i, player_info_list)
        if (i->client_id == client_id) i->destroy();

    player_info_list.update();
}

void disconnectFromServer()
{
    soundManager->stopMusic();

    if (game_client) game_client->destroy();
    if (game_server.isAlive()) game_server->destroy();
    if (gameGlobalInfo) gameGlobalInfo->destroy();
    if (gameMasterActions) gameMasterActions->destroy();
    foreach (PlayerInfo, i, player_info_list) i->destroy();
    if (my_player_info) my_player_info->destroy();
}

std::unordered_set<int32_t> EpsilonServer::onVoiceChat(int32_t client_id, int32_t target_identifier)
{
    // Broadcast voice to the player's ship only.
    if (target_identifier == 0)
    {
        sp::ecs::Entity ship;
        foreach (PlayerInfo, i, player_info_list)
            if (i->client_id == client_id) ship = i->ship;

        std::unordered_set<int32_t> result;
        foreach (PlayerInfo, i, player_info_list)
        {
            if (i->ship == ship && i->client_id != client_id)
                result.insert(i->client_id);
        }

        return result;
    }

    // Otherwise, broadcast voice to everyone.
    return GameServer::onVoiceChat(client_id, target_identifier);
}
