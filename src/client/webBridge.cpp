#include "client/webBridge.h"

#include "engine.h"
#include "gameGlobalInfo.h"
#include "playerInfo.h"
#include "crewPosition.h"
#include "multiplayer_client.h"
#include "logging.h"
#include "components/collision.h"
#include "components/faction.h"
#include "components/hull.h"
#include "components/impulse.h"
#include "components/mounts.h"
#include "components/name.h"
#include "components/player.h"
#include "components/radar.h"
#include "components/reactor.h"
#include "components/shields.h"
#include "components/shipsystem.h"
#include "ecs/query.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace
{
std::string json_escape(const std::string& value)
{
    std::string out;
    out.reserve(value.size() + 8);
    for (char c : value)
    {
        switch (c)
        {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out += c; break;
        }
    }
    return out;
}

const char* disconnect_error_name(GameClient::DisconnectReason reason)
{
    switch (reason)
    {
    case GameClient::DisconnectReason::None: return "";
    case GameClient::DisconnectReason::FailedToConnect: return "failed-to-connect";
    case GameClient::DisconnectReason::VersionMismatch: return "version-mismatch";
    case GameClient::DisconnectReason::BadCredentials: return "bad-credentials";
    case GameClient::DisconnectReason::TimedOut: return "timed-out";
    case GameClient::DisconnectReason::ClosedByServer: return "closed-by-server";
    case GameClient::DisconnectReason::Unknown: return "unknown";
    }
    return "unknown";
}

std::string status_name(GameClient::Status status)
{
    switch (status)
    {
    case GameClient::Connecting: return "connecting";
    case GameClient::Authenticating: return "authenticating";
    case GameClient::WaitingForPassword: return "authenticating";
    case GameClient::Connected: return "connected";
    case GameClient::Disconnected: return "disconnected";
    }
    return "disconnected";
}

const char* alert_name(AlertLevel level)
{
    switch (level)
    {
    case AlertLevel::Normal: return "normal";
    case AlertLevel::YellowAlert: return "yellow";
    case AlertLevel::RedAlert: return "red";
    default: return "normal";
    }
}

sp::ecs::Entity my_ship()
{
    if (my_player_info) return my_player_info->ship;
    return {};
}

std::string first_position(PlayerInfo* info)
{
    if (!info || info->crew_positions.empty()) return "";
    for (auto position : info->crew_positions[0]) return crewPositionToString(position);
    return "";
}

void append_number(std::ostringstream& out, float value)
{
    if (!std::isfinite(value)) value = 0.0f;
    out << value;
}

std::string build_state()
{
    std::ostringstream out;
    out << std::fixed << std::setprecision(3);
    out << "{";
    out << "\"version\":1";
    out << ",\"status\":\"" << (game_client ? status_name(game_client->getStatus()) : "disconnected") << "\"";
    out << ",\"client_id\":" << (game_client ? game_client->getClientId() : -1);
    if (game_client && game_client->getStatus() == GameClient::Disconnected)
    {
        const char* error = disconnect_error_name(game_client->getDisconnectReason());
        if (error[0])
            out << ",\"error\":\"" << error << "\"";
    }

    auto ship = my_ship();
    out << ",\"ship\":\"";
    if (auto callsign = ship.getComponent<CallSign>()) out << json_escape(callsign->callsign);
    out << "\"";

    std::string position;
    if (my_player_info && !my_player_info->crew_positions.empty())
        position = first_position(*my_player_info);
    out << ",\"position\":\"" << position << "\"";
    out << ",\"selected_position\":\"" << position << "\"";

    float hull = 0.0f;
    if (auto h = ship.getComponent<Hull>())
        hull = (h->max > 0.0f) ? h->current / h->max : 0.0f;
    out << ",\"hull\":"; append_number(out, hull);

    float front = 0.0f, rear = 0.0f;
    bool shields_enabled = false;
    if (auto shields = ship.getComponent<Shields>())
    {
        shields_enabled = shields->active;
        if (shields->entries.size() > 0 && shields->entries[0].max > 0.0f)
            front = shields->entries[0].level / shields->entries[0].max;
        if (shields->entries.size() > 1 && shields->entries[1].max > 0.0f)
            rear = shields->entries[1].level / shields->entries[1].max;
    }
    out << ",\"shields\":{\"front\":"; append_number(out, front);
    out << ",\"rear\":"; append_number(out, rear); out << "}";
    out << ",\"shields_enabled\":" << (shields_enabled ? "true" : "false");

    float energy = 0.0f;
    float energy_max = 0.0f;
    if (auto reactor = ship.getComponent<Reactor>())
    {
        energy = reactor->energy;
        energy_max = reactor->max_energy;
    }
    out << ",\"energy\":"; append_number(out, energy);
    out << ",\"energy_max\":"; append_number(out, energy_max);

    float impulse = 0.0f;
    if (auto engine = ship.getComponent<ImpulseEngine>())
        impulse = engine->actual;
    out << ",\"impulse\":"; append_number(out, impulse);

    float heading = 0.0f;
    if (auto transform = ship.getComponent<sp::Transform>())
    {
        // Transform rotation is 0 = east; the bridge exposes compass heading
        // (0 = north, clockwise) to match Entity:getHeading() and the HUD.
        heading = std::fmod(transform->getRotation() + 90.0f, 360.0f);
        if (heading < 0.0f) heading += 360.0f;
    }
    out << ",\"heading\":"; append_number(out, heading);

    const char* alert = "normal";
    if (auto control = ship.getComponent<PlayerControl>())
        alert = alert_name(control->alert_level);
    out << ",\"alert\":\"" << alert << "\"";
    out << ",\"time\":"; append_number(out, engine ? engine->getElapsedTime() : 0.0f);

    out << ",\"systems\":{";
    bool first_system = true;
    for (int i = 0; i < static_cast<int>(ShipSystem::Type::COUNT); ++i)
    {
        auto type = static_cast<ShipSystem::Type>(i);
        auto* system = ShipSystem::get(ship, type);
        if (!system) continue;
        if (!first_system) out << ",";
        first_system = false;
        out << "\"" << getSystemName(type) << "\":";
        append_number(out, system->power_level);
    }
    out << "}";

    out << ",\"tubes\":[";
    bool first_tube = true;
    int tube_index = 0;
    if (auto mounts = ship.getComponent<Mounts>())
    {
        for (auto& mount : mounts->mounts)
        {
            if (mount.type != MountType::MissileWeapon) continue;
            if (!first_tube) out << ",";
            first_tube = false;
            const char* state = "empty";
            switch (mount.state)
            {
            case MountState::Empty: state = "empty"; break;
            case MountState::Loading: state = "loading"; break;
            case MountState::Loaded: state = "loaded"; break;
            case MountState::Unloading: state = "unloading"; break;
            case MountState::Firing: state = "firing"; break;
            }
            out << "{\"index\":" << tube_index
                << ",\"state\":\"" << state << "\""
                << ",\"type_loaded\":" << mount.type_loaded << "}";
            tube_index++;
        }
    }
    out << "]";

    out << ",\"players\":[";
    bool first_player = true;
    foreach (PlayerInfo, info, player_info_list)
    {
        if (!first_player) out << ",";
        first_player = false;
        out << "{\"client_id\":" << info->client_id
            << ",\"name\":\"" << json_escape(info->name) << "\""
            << ",\"position\":\"" << first_position(*info) << "\"}";
    }
    out << "]";

    out << ",\"crew_positions\":[";
    bool first_position_entry = true;
    // Offer every position this ship allows, not just the ones already staffed.
    if (auto control = ship.getComponent<PlayerControl>())
    {
        for (auto cp : control->allowed_positions)
        {
            if (!first_position_entry) out << ",";
            first_position_entry = false;
            out << "\"" << crewPositionToString(cp) << "\"";
        }
    }
    else if (my_player_info && !my_player_info->crew_positions.empty())
    {
        for (auto cp : my_player_info->crew_positions[0])
        {
            if (!first_position_entry) out << ",";
            first_position_entry = false;
            out << "\"" << crewPositionToString(cp) << "\"";
        }
    }
    out << "]";

    float radar_range = 5000.0f;
    if (auto lrr = ship.getComponent<LongRangeRadar>())
        radar_range = lrr->short_range;
    out << ",\"radar_range\":"; append_number(out, radar_range);

    out << ",\"radar\":[";
    bool first_contact = true;
    int contact_count = 0;
    if (ship)
    {
        auto ship_transform = ship.getComponent<sp::Transform>();
        const glm::vec2 ship_position = ship_transform ? ship_transform->getPosition() : glm::vec2(0.0f);
        for (auto [entity, trace, transform] : sp::ecs::Query<RadarTrace, sp::Transform>())
        {
            if (entity == ship) continue;
            auto delta = transform.getPosition() - ship_position;
            if (glm::length(delta) > radar_range) continue;

            const char* faction = "unknown";
            if (entity.hasComponent<Faction>() && ship.hasComponent<Faction>())
            {
                switch (Faction::getRelation(ship, entity))
                {
                case FactionRelation::Friendly: faction = "friendly"; break;
                case FactionRelation::Enemy: faction = "hostile"; break;
                case FactionRelation::Neutral: faction = "neutral"; break;
                }
            }

            if (!first_contact) out << ",";
            first_contact = false;
            out << "{\"x\":"; append_number(out, delta.x);
            out << ",\"y\":"; append_number(out, delta.y);
            out << ",\"faction\":\"" << faction << "\"";
            out << ",\"size\":"; append_number(out, std::clamp(trace.max_size, 1.0f, 256.0f));
            out << "}";
            if (++contact_count >= 200) break;
        }
    }
    out << "]";

    out << ",\"log\":[]";
    out << "}";
    return out.str();
}

const char* find_value(const std::string& json, const char* key)
{
    std::string needle = std::string("\"") + key + "\"";
    auto pos = json.find(needle);
    if (pos == std::string::npos) return nullptr;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return nullptr;
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) ++pos;
    return json.c_str() + pos;
}

std::string read_string(const std::string& json, const char* key)
{
    const char* value = find_value(json, key);
    if (!value || *value != '"') return "";
    const char* end = std::strchr(value + 1, '"');
    if (!end) return "";
    return std::string(value + 1, end);
}

bool read_bool(const std::string& json, const char* key, bool fallback)
{
    const char* value = find_value(json, key);
    if (!value) return fallback;
    return std::strncmp(value, "true", 4) == 0;
}

float read_number(const std::string& json, const char* key, float fallback)
{
    const char* value = find_value(json, key);
    if (!value) return fallback;
    char* end = nullptr;
    float result = std::strtof(value, &end);
    return end == value ? fallback : result;
}

std::string response(bool ok, const std::string& cmd, const std::string& error = "")
{
    std::ostringstream out;
    out << "{\"ok\":" << (ok ? "true" : "false") << ",\"cmd\":\"" << json_escape(cmd) << "\"";
    if (!ok) out << ",\"error\":\"" << json_escape(error) << "\"";
    out << "}";
    return out.str();
}

ShipSystem::Type parse_system(const std::string& name)
{
    for (int i = 0; i < static_cast<int>(ShipSystem::Type::COUNT); ++i)
    {
        auto type = static_cast<ShipSystem::Type>(i);
        if (getSystemName(type) == name) return type;
    }
    return ShipSystem::Type::None;
}

std::string handle_command(const std::string& json)
{
    const std::string cmd = read_string(json, "cmd");
    if (cmd.empty()) return response(false, "", "invalid-json");
    if (!game_client || game_client->getStatus() != GameClient::Connected || !my_player_info)
        return response(false, cmd, "not-connected");

    if (cmd == "impulse")
    {
        float value = std::clamp(read_number(json, "value", 0.0f), -1.0f, 1.0f);
        my_player_info->commandImpulse(value);
        return response(true, cmd);
    }
    if (cmd == "rotate")
    {
        // The HUD sends a compass heading; commandTargetRotation expects
        // EmptyEpsilon's rotation convention (0 = east).
        float heading = read_number(json, "value", 0.0f);
        float rotation = std::fmod(heading + 270.0f, 360.0f);
        if (rotation < 0.0f) rotation += 360.0f;
        my_player_info->commandTargetRotation(rotation);
        return response(true, cmd);
    }
    if (cmd == "shields")
    {
        my_player_info->commandSetShields(read_bool(json, "value", true));
        return response(true, cmd);
    }
    if (cmd == "power")
    {
        auto system = parse_system(read_string(json, "system"));
        if (system == ShipSystem::Type::None) return response(false, cmd, "unsupported");
        float value = std::clamp(read_number(json, "value", 1.0f), 0.0f, 3.0f);
        my_player_info->commandSetSystemPowerRequest(system, value);
        return response(true, cmd);
    }
    if (cmd == "fire")
    {
        int tube = static_cast<int>(read_number(json, "tube", 0.0f));
        int tube_count = 0;
        if (auto mounts = my_ship().getComponent<Mounts>())
            for (auto& mount : mounts->mounts)
                if (mount.type == MountType::MissileWeapon) tube_count++;
        if (tube < 0 || tube >= tube_count) return response(false, cmd, "unsupported");
        my_player_info->commandFireTube(tube, read_number(json, "target_angle", 0.0f));
        return response(true, cmd);
    }
    if (cmd == "position")
    {
        auto position = tryParseCrewPosition(read_string(json, "value"));
        if (!position) return response(false, cmd, "unsupported");
        // Plan A has a single control surface. Deactivate the other positions
        // so the server's selected position matches the visible panel.
        for (int i = 0; i < static_cast<int>(CrewPosition::MAX); ++i)
        {
            auto other = static_cast<CrewPosition>(i);
            if (other != *position)
                my_player_info->commandSetCrewPosition(0, other, false);
        }
        my_player_info->commandSetCrewPosition(0, *position, true);
        return response(true, cmd);
    }
    if (cmd == "ship")
    {
        std::string wanted = read_string(json, "value");
        for (auto [entity, pc] : sp::ecs::Query<PlayerControl>())
        {
            (void)pc;
            auto callsign = entity.getComponent<CallSign>();
            if (callsign && wanted.size() > 0 && callsign->callsign.find(wanted) != -1)
            {
                my_player_info->commandSetShip(entity);
                return response(true, cmd);
            }
        }
        return response(false, cmd, "unsupported");
    }
    return response(false, cmd, "unsupported");
}
} // namespace

extern "C" {

const char* ee_bridge_get_state()
{
    static std::string state;
    state = build_state();
    return state.c_str();
}

const char* ee_bridge_send_command(const char* json)
{
    static std::string result;
    result = handle_command(json ? json : "");
    return result.c_str();
}

const char* ee_get_state_json()
{
    return ee_bridge_get_state();
}

const char* ee_send_command(const char* json)
{
    return ee_bridge_send_command(json);
}
}
