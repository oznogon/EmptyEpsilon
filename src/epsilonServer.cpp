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

#ifndef EMSCRIPTEN
    // Optional WebSocket endpoint for browser clients. Tests may override the
    // port with EE_TEST_WS_PORT; otherwise use the websocket_port preference.
    int websocket_port = PreferencesManager::get("websocket_port").toInt();
    if (const char* env_port = getenv("EE_TEST_WS_PORT"))
        websocket_port = atoi(env_port);
    if (websocket_port > 0 && websocket_port <= 65535)
        startWebsocketListener(websocket_port, PreferencesManager::get("websocket_origin"));
#endif

    const int metrics_port = PreferencesManager::get("metrics_server").toInt();
    if (metrics_port >= 1024)
    {
        if (metrics_port > 65535)
            LOG(Warning, "[server] metrics_server ", string(metrics_port), " is out of valid range (1024 to 65535). Prometheus metrics endpoint not enabled.");
        else
        {
            LOG(Info, "[server] Prometheus metrics endpoint enabled at /metrics on port ", metrics_port);
            new PrometheusMetricsServer(metrics_port);
            setCollectNetworkStats(true);
        }
    }
    else if (metrics_port == 0)
        LOG(Warning, "[server] metrics_server is either not set or not an integer. Prometheus metrics endpoint not enabled.");
    else
        LOG(Warning, "[server] metrics_server ", string(metrics_port), " is invalid. Prometheus metrics endpoint not enabled.");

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
