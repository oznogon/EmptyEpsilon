#include "client/webBridge.h"

#include "engine.h"
#include "gameGlobalInfo.h"
#include "playerInfo.h"
#include "crewPosition.h"
#include "multiplayer_client.h"
#include "logging.h"

#include "components/analysisTarget.h"
#include "components/beamweapon.h"
#include "components/briefing.h"
#include "components/collision.h"
#include "components/comms.h"
#include "components/coolant.h"
#include "components/database.h"
#include "components/docking.h"
#include "components/drone.h"
#include "components/faction.h"
#include "components/hacking.h"
#include "components/hull.h"
#include "components/impulse.h"
#include "components/internalrooms.h"
#include "components/jumpdrive.h"
#include "components/maneuveringthrusters.h"
#include "components/missiletubes.h"
#include "components/mounts.h"
#include "components/name.h"
#include "components/player.h"
#include "components/probe.h"
#include "components/radar.h"
#include "components/radarblock.h"
#include "components/reactor.h"
#include "components/scanning.h"
#include "components/selfdestruct.h"
#include "components/shiplog.h"
#include "components/shields.h"
#include "components/shipsystem.h"
#include "components/target.h"
#include "components/utilityBeam.h"
#include "components/warpdrive.h"
#include "components/customshipfunction.h"
#include "components/zone.h"
#include "ecs/query.h"
#include "systems/radarblock.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

using json = nlohmann::json;

namespace
{
constexpr int MAX_RADAR_CONTACTS = 500;
constexpr int MAX_SHIP_LOG_ENTRIES = 500;

std::string id_of(sp::ecs::Entity entity)
{
    return entity ? entity.toString() : std::string();
}

std::string color_string(glm::u8vec4 color)
{
    char buffer[10];
    std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X%02X",
        static_cast<unsigned>(color.r), static_cast<unsigned>(color.g),
        static_cast<unsigned>(color.b), static_cast<unsigned>(color.a));
    return buffer;
}

const char* relation_name(FactionRelation relation)
{
    switch (relation)
    {
    case FactionRelation::Friendly: return "friendly";
    case FactionRelation::Enemy: return "hostile";
    case FactionRelation::Neutral: break;
    }
    return "neutral";
}

const char* scan_state_name(ScanState::State state)
{
    switch (state)
    {
    case ScanState::State::NotScanned: return "not_scanned";
    case ScanState::State::FriendOrFoeIdentified: return "friend_or_foe";
    case ScanState::State::SimpleScan: return "simple";
    case ScanState::State::FullScan: return "full";
    }
    return "not_scanned";
}

const char* comms_state_name(CommsTransmitter::State state)
{
    switch (state)
    {
    case CommsTransmitter::State::Inactive: return "inactive";
    case CommsTransmitter::State::OpeningChannel: return "opening";
    case CommsTransmitter::State::BeingHailed: return "being_hailed";
    case CommsTransmitter::State::BeingHailedByGM: return "being_hailed_gm";
    case CommsTransmitter::State::ChannelOpen: return "open";
    case CommsTransmitter::State::ChannelOpenPlayer: return "open_player";
    case CommsTransmitter::State::ChannelOpenGM: return "open_gm";
    case CommsTransmitter::State::ChannelFailed: return "failed";
    case CommsTransmitter::State::ChannelBroken: return "broken";
    case CommsTransmitter::State::ChannelClosed: return "closed";
    }
    return "inactive";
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

sp::ecs::Entity my_ship()
{
    if (my_player_info) return my_player_info->ship;
    return {};
}

template<typename T>
std::vector<std::string> active_positions(T info)
{
    std::vector<std::string> result;
    if (!info || info->crew_positions.empty()) return result;
    for (auto position : info->crew_positions[0])
        result.push_back(crewPositionToString(position));
    return result;
}

std::vector<std::string> allowed_positions(sp::ecs::Entity ship)
{
    std::vector<std::string> result;
    if (auto control = ship.getComponent<PlayerControl>())
    {
        for (auto position : control->allowed_positions)
            result.push_back(crewPositionToString(position));
    }
    else if (my_player_info && !my_player_info->crew_positions.empty())
    {
        for (auto position : my_player_info->crew_positions[0])
            result.push_back(crewPositionToString(position));
    }
    return result;
}

float hull_ratio(sp::ecs::Entity entity)
{
    if (auto hull = entity.getComponent<Hull>())
        return hull->max > 0.0f ? hull->current / hull->max : 0.0f;
    return 0.0f;
}

void add_shields(json& out, sp::ecs::Entity entity)
{
    out["active"] = false;
    out["frequency"] = -1;
    out["calibration_time"] = 0.0f;
    out["calibration_delay"] = 0.0f;
    out["entries"] = json::array();
    if (auto shields = entity.getComponent<Shields>())
    {
        out["active"] = shields->active;
        out["frequency"] = shields->frequency;
        out["calibration_time"] = shields->calibration_time;
        out["calibration_delay"] = shields->calibration_delay;
        for (auto& entry : shields->entries)
        {
            out["entries"].push_back({
                {"level", entry.level},
                {"max", entry.max},
                {"percentage", entry.max > 0.0f ? entry.level / entry.max : 0.0f},
            });
        }
    }
}

json systems_json(sp::ecs::Entity ship);

json entity_details(sp::ecs::Entity entity, sp::ecs::Entity viewer)
{
    json out = json::object();
    if (!entity) return out;
    out["id"] = id_of(entity);
    out["exists"] = true;

    if (auto callsign = entity.getComponent<CallSign>())
        out["callsign"] = callsign->callsign;
    if (auto type_name = entity.getComponent<TypeName>())
    {
        out["type"] = type_name->type_name;
        out["type_name"] = type_name->localized;
    }

    auto faction = entity.getComponent<Faction>();
    if (faction)
    {
        auto& info = Faction::getInfo(entity);
        out["faction"] = info.name;
        out["faction_name"] = info.locale_name.empty() ? info.name : info.locale_name;
    }
    else
    {
        out["faction"] = "unknown";
        out["faction_name"] = "Unknown";
    }
    out["relation"] = relation_name(Faction::getRelation(viewer, entity));

    out["hull"] = hull_ratio(entity);
    auto hull = entity.getComponent<Hull>();
    out["hull_current"] = hull ? hull->current : 0.0f;
    out["hull_max"] = hull ? hull->max : 0.0f;

    auto shields = json::object();
    add_shields(shields, entity);
    out["shields"] = shields;

    if (auto transform = entity.getComponent<sp::Transform>())
    {
        out["x"] = transform->getPosition().x;
        out["y"] = transform->getPosition().y;
        out["rotation"] = transform->getRotation();
    }
    if (auto physics = entity.getComponent<sp::Physics>())
    {
        auto velocity = physics->getVelocity();
        out["velocity_x"] = velocity.x;
        out["velocity_y"] = velocity.y;
        out["velocity"] = glm::length(velocity);
        out["angular_velocity"] = physics->getAngularVelocity();
    }
    if (auto viewer_transform = viewer.getComponent<sp::Transform>())
    {
        if (auto entity_transform = entity.getComponent<sp::Transform>())
        {
            auto delta = entity_transform->getPosition() - viewer_transform->getPosition();
            out["distance"] = glm::length(delta);
            out["bearing"] = std::fmod(glm::degrees(std::atan2(delta.x, -delta.y)) + 360.0f, 360.0f);
        }
    }
    if (auto scan_state = entity.getComponent<ScanState>())
        out["scan_state"] = scan_state_name(scan_state->getStateFor(viewer));
    else
        out["scan_state"] = "none";

    if (auto description = entity.getComponent<ScienceDescription>())
    {
        out["description"] = {
            {"not_scanned", description->not_scanned},
            {"friend_or_foe", description->friend_or_foe_identified},
            {"simple", description->simple_scan},
            {"full", description->full_scan},
        };
    }

    out["can_scan"] = entity.hasComponent<ScienceDescription>() || entity.hasComponent<ScanState>();
    out["can_comms"] = entity.hasComponent<CommsReceiver>();
    out["can_hack"] = entity.hasComponent<HackingTarget>();
    out["can_beam"] = entity.hasComponent<Hull>() || entity.hasComponent<Shields>();
    out["can_missile"] = entity.hasComponent<Hull>() || entity.hasComponent<Shields>();
    out["can_utility"] = entity.hasComponent<UtilityBeam>() || entity.hasComponent<Hull>();
    out["systems"] = systems_json(entity);

    return out;
}

json radar_entry(sp::ecs::Entity entity, sp::ecs::Entity viewer, const glm::vec2& origin)
{
    json out = json::object();
    out["id"] = id_of(entity);
    out["valid"] = true;

    auto transform = entity.getComponent<sp::Transform>();
    glm::vec2 position = transform ? transform->getPosition() : glm::vec2{};
    out["x"] = position.x - origin.x;
    out["y"] = position.y - origin.y;
    out["world_x"] = position.x;
    out["world_y"] = position.y;
    out["distance"] = glm::length(position - origin);
    out["bearing"] = std::fmod(glm::degrees(std::atan2(position.x - origin.x, -(position.y - origin.y))) + 360.0f, 360.0f);
    out["rotation"] = transform ? transform->getRotation() : 0.0f;

    if (auto callsign = entity.getComponent<CallSign>())
        out["callsign"] = callsign->callsign;
    if (auto type_name = entity.getComponent<TypeName>())
        out["type_name"] = type_name->localized.empty() ? type_name->type_name : type_name->localized;
    if (auto trace = entity.getComponent<RadarTrace>())
    {
        out["size"] = trace->max_size;
        out["min_size"] = trace->min_size;
        out["radius"] = trace->radius;
        out["icon"] = trace->icon;
        out["color"] = color_string(trace->color);
        out["flags"] = trace->flags;
        out["long_range"] = (trace->flags & RadarTrace::LongRange) != 0;
        out["color_by_faction"] = (trace->flags & RadarTrace::ColorByFaction) != 0;
        out["rotate"] = (trace->flags & RadarTrace::Rotate) != 0;
        out["arrow_if_not_scanned"] = (trace->flags & RadarTrace::ArrowIfNotScanned) != 0;
        out["blend_add"] = (trace->flags & RadarTrace::BlendAdd) != 0;
    }
    else
    {
        out["size"] = 16.0f;
        out["min_size"] = 16.0f;
        out["radius"] = 0.0f;
        out["icon"] = "";
        out["color"] = "#FFFFFFFF";
        out["flags"] = 0;
        out["long_range"] = false;
        out["color_by_faction"] = false;
        out["rotate"] = false;
        out["arrow_if_not_scanned"] = false;
        out["blend_add"] = false;
    }

    out["relation"] = relation_name(Faction::getRelation(viewer, entity));
    if (entity.hasComponent<Faction>())
    {
        auto& info = Faction::getInfo(entity);
        out["faction"] = info.name;
        out["faction_name"] = info.locale_name.empty() ? info.name : info.locale_name;
    }
    else
    {
        out["faction"] = "unknown";
        out["faction_name"] = "Unknown";
    }

    out["hull"] = hull_ratio(entity);
    out["scan_state"] = entity.getComponent<ScanState>()
        ? scan_state_name(entity.getComponent<ScanState>()->getStateFor(viewer)) : "none";
    out["can_scan"] = entity.hasComponent<ScienceDescription>() || entity.hasComponent<ScanState>();
    out["can_comms"] = entity.hasComponent<CommsReceiver>();
    out["can_hack"] = entity.hasComponent<HackingTarget>();
    out["can_beam"] = entity.hasComponent<Hull>() || entity.hasComponent<Shields>();
    out["can_missile"] = entity.hasComponent<Hull>() || entity.hasComponent<Shields>();
    out["can_utility"] = entity.hasComponent<UtilityBeam>() || entity.hasComponent<Hull>();

    if (auto shields = entity.getComponent<Shields>())
    {
        out["shields"] = json::array();
        for (auto& entry : shields->entries)
            out["shields"].push_back(entry.max > 0.0f ? entry.level / entry.max : 0.0f);
        out["shields_active"] = shields->active;
        out["shield_frequency"] = shields->frequency;
    }

    if (auto physics = entity.getComponent<sp::Physics>())
    {
        auto velocity = physics->getVelocity();
        out["velocity_x"] = velocity.x;
        out["velocity_y"] = velocity.y;
        out["velocity"] = glm::length(velocity);
    }

    if (auto target = viewer.getComponent<Target>())
        out["targeted"] = target->entity == entity;

    return out;
}

enum class RadarVisibility
{
    All,
    Nebula,
    FriendlyShortRange,
};

json radar_contacts(sp::ecs::Entity viewer, const glm::vec2& origin, float range,
    RadarVisibility visibility, float short_range)
{
    json contacts = json::array();
    int count = 0;
    for (auto [entity, trace, transform] : sp::ecs::Query<RadarTrace, sp::Transform>())
    {
        if (entity == viewer) continue;
        const float distance = glm::length(transform.getPosition() - origin);
        if (range > 0.0f && distance > range && !(trace.flags & RadarTrace::LongRange)) continue;

        if (visibility == RadarVisibility::Nebula)
        {
            if (!entity.hasComponent<RadarBlock>()
                && RadarBlockSystem::isRadarBlockedFrom(origin, entity, short_range)) continue;
        }
        else if (visibility == RadarVisibility::FriendlyShortRange)
        {
            bool visible = entity.hasComponent<NeverRadarBlocked>();
            if (!visible)
            {
                for (auto [friendly, ssrr, friendly_transform] : sp::ecs::Query<ShareShortRangeRadar, sp::Transform>())
                {
                    (void)ssrr;
                    if (Faction::getRelation(viewer, friendly) != FactionRelation::Friendly) continue;
                    const float friendly_range = getEffectiveShortRangeRadarRange(friendly);
                    if (glm::length(friendly_transform.getPosition() - transform.getPosition()) > friendly_range + trace.radius) continue;
                    if (RadarBlockSystem::isRadarBlockedFrom(friendly_transform.getPosition(), entity, friendly_range)) continue;
                    visible = true;
                    break;
                }
                if (!visible && viewer)
                {
                    const float friendly_range = getEffectiveShortRangeRadarRange(viewer);
                    if (glm::length(origin - transform.getPosition()) <= friendly_range + trace.radius
                        && !RadarBlockSystem::isRadarBlockedFrom(origin, entity, friendly_range))
                        visible = true;
                }
            }
            if (!visible) continue;
        }

        contacts.push_back(radar_entry(entity, viewer, origin));
        if (++count >= MAX_RADAR_CONTACTS) break;
    }
    return contacts;
}

json systems_json(sp::ecs::Entity ship)
{
    json systems = json::object();
    for (int i = 0; i < static_cast<int>(ShipSystem::Type::COUNT); ++i)
    {
        auto type = static_cast<ShipSystem::Type>(i);
        auto* system = ShipSystem::get(ship, type);
        if (!system) continue;
        systems[getSystemName(type)] = {
            {"id", getSystemName(type)},
            {"name", getLocaleSystemName(type)},
            {"power", system->power_level},
            {"power_request", system->power_request},
            {"coolant", system->coolant_level},
            {"coolant_request", system->coolant_request},
            {"heat", system->heat_level},
            {"health", system->health},
            {"health_max", system->health_max},
            {"hacked", system->hacked_level},
            {"effectiveness", system->getSystemEffectiveness()},
            {"can_be_hacked", system->can_be_hacked},
        };
    }
    return systems;
}

json mounts_json(sp::ecs::Entity ship)
{
    json tubes = json::array();
    json beams = json::array();
    json utility_beams = json::array();
    if (auto mounts = ship.getComponent<Mounts>())
    {
        int tube_index = 0;
        for (size_t i = 0; i < mounts->mounts.size(); ++i)
        {
            auto& mount = mounts->mounts[i];
            json base = {
                {"index", static_cast<int>(i)},
                {"type", static_cast<int>(mount.type)},
                {"x", mount.position.x},
                {"y", mount.position.y},
                {"direction", mount.direction},
                {"turret_direction", mount.turret_direction},
                {"turret_arc", mount.turret_arc},
                {"arc", mount.arc},
                {"range", mount.range},
                {"cooldown", mount.cooldown},
                {"active", mount.active},
                {"firing", mount.is_firing},
                {"turret_locked", mount.turret_locked},
            };

            if (mount.type == MountType::MissileWeapon)
            {
                const char* state = "empty";
                switch (mount.state)
                {
                case MountState::Empty: state = "empty"; break;
                case MountState::Loading: state = "loading"; break;
                case MountState::Loaded: state = "loaded"; break;
                case MountState::Unloading: state = "unloading"; break;
                case MountState::Firing: state = "firing"; break;
                }
                base["tube_index"] = tube_index++;
                base["state"] = state;
                base["type_loaded"] = mount.type_loaded;
                base["type_allowed_mask"] = mount.type_allowed_mask;
                base["load_time"] = mount.load_time;
                base["delay"] = mount.delay;
                base["target_angle"] = mount.target_angle;
                base["fire_count"] = mount.fire_count;
                base["missile_size"] = static_cast<int>(mount.missile_size);
                if (mount.type_loaded >= 0)
                    base["type_loaded_name"] = MissileWeaponDataRegistry::instance().getLocaleNameForIndex(mount.type_loaded);
                tubes.push_back(base);
            }
            else if (mount.type == MountType::BeamWeapon)
            {
                base["damage"] = mount.damage;
                base["arc_color"] = color_string(mount.arc_color);
                base["arc_color_fire"] = color_string(mount.arc_color_fire);
                beams.push_back(base);
            }
            else
            {
                base["strength"] = mount.strength;
                base["max_arc"] = mount.max_arc;
                base["max_range"] = mount.max_range;
                base["custom_beam_mode"] = mount.custom_beam_mode;
                utility_beams.push_back(base);
            }
        }
    }
    return {{"tubes", tubes}, {"beams", beams}, {"utility_beams", utility_beams}};
}

json waypoints_json(sp::ecs::Entity ship)
{
    json out = json::object();
    out["points"] = json::array();
    out["routes"] = json::array();
    if (auto waypoints = ship.getComponent<Waypoints>())
    {
        for (auto& point : waypoints->waypoints)
            out["points"].push_back({{"id", point.id}, {"set_id", point.set_id}, {"x", point.position.x}, {"y", point.position.y}});
        for (bool route : waypoints->is_route)
            out["routes"].push_back(route);
    }
    return out;
}

json ship_log_json(sp::ecs::Entity ship)
{
    json out = json::array();
    if (auto log = ship.getComponent<ShipLog>())
    {
        const size_t count = log->size();
        const size_t start = count > MAX_SHIP_LOG_ENTRIES ? count - MAX_SHIP_LOG_ENTRIES : 0;
        for (size_t i = start; i < count; ++i)
        {
            auto& entry = log->get(i);
            out.push_back({
                {"prefix", entry.prefix},
                {"text", entry.text},
                {"color", color_string(entry.color)},
            });
        }
    }
    return out;
}

json internal_rooms_json(sp::ecs::Entity ship)
{
    json out = json::object();
    out["rooms"] = json::array();
    out["doors"] = json::array();
    out["crew"] = json::array();
    if (auto rooms = ship.getComponent<InternalRooms>())
    {
        out["auto_repair"] = rooms->auto_repair_enabled;
        for (auto& room : rooms->rooms)
        {
            out["rooms"].push_back({
                {"x", room.position.x},
                {"y", room.position.y},
                {"w", room.size.x},
                {"h", room.size.y},
                {"system", room.system == ShipSystem::Type::None ? "" : getSystemName(room.system)},
            });
        }
        for (auto& door : rooms->doors)
        {
            out["doors"].push_back({
                {"x", door.position.x},
                {"y", door.position.y},
                {"horizontal", door.horizontal},
            });
        }
    }
    for (auto [entity, crew] : sp::ecs::Query<InternalCrew>())
    {
        if (crew.ship != ship) continue;
        out["crew"].push_back({
            {"id", id_of(entity)},
            {"x", crew.position.x},
            {"y", crew.position.y},
            {"target_x", crew.target_position.x},
            {"target_y", crew.target_position.y},
            {"action", static_cast<int>(crew.action)},
            {"direction", static_cast<int>(crew.direction)},
            {"action_delay", crew.action_delay},
        });
    }
    return out;
}

json docking_json(sp::ecs::Entity ship)
{
    json out = json::object();
    out["berths"] = json::array();
    out["docked"] = json::array();
    out["port"] = json::object();

    if (auto bay = ship.getComponent<DockingBay>())
    {
        for (size_t i = 0; i < bay->berths.size(); ++i)
        {
            auto& berth = bay->berths[i];
            json entry = {
                {"index", static_cast<int>(i)},
                {"type", static_cast<int>(berth.type)},
                {"type_name", bay->getTypeName(berth.type)},
                {"icon", bay->getTypeIcon(berth.type)},
                {"docked", id_of(berth.docked_entity)},
                {"move_progress", berth.move_progress},
                {"move_target", berth.move_target_berth},
                {"transfer_direction", static_cast<int>(berth.transfer_direction)},
                {"transfer_rate", berth.transfer_rate},
            };
            if (berth.docked_entity)
            {
                entry["trace"] = radar_entry(berth.docked_entity, ship, glm::vec2{});
                entry["details"] = entity_details(berth.docked_entity, ship);
                if (auto reactor = berth.docked_entity.getComponent<Reactor>())
                {
                    entry["energy"] = reactor->energy;
                    entry["energy_max"] = reactor->max_energy;
                }
                if (auto probes = berth.docked_entity.getComponent<ScanProbeLauncher>())
                {
                    entry["probes"] = probes->stock;
                    entry["probes_max"] = probes->max;
                }
                if (auto tubes = berth.docked_entity.getComponent<MissileTubes>())
                {
                    entry["missiles"] = json::array();
                    for (int n = 0; n < MW_MaxTypes; ++n)
                        entry["missiles"].push_back({{"type", n}, {"amount", tubes->storage[n]}, {"max", tubes->storage_max[n]}});
                }
            }
            out["berths"].push_back(entry);
        }
    }

    if (auto port = ship.getComponent<DockingPort>())
    {
        out["port"] = {
            {"present", true},
            {"dock_class", port->dock_class},
            {"dock_subclass", port->dock_subclass},
            {"state", static_cast<int>(port->state)},
            {"target", id_of(port->target)},
            {"auto_reload_missiles", port->auto_reload_missiles},
            {"auto_reload_missile_delay", port->auto_reload_missile_delay},
            {"auto_reload_missile_time", port->auto_reload_missile_time},
        };
    }

    return out;
}

json drone_json(sp::ecs::Entity ship)
{
    json out = json::object();
    out["available"] = json::array();
    out["linked"] = "";
    out["controller"] = json::object();
    if (auto link = ship.getComponent<DroneLink>())
        out["linked"] = id_of(link->linked_drone);
    if (auto controller = ship.getComponent<DroneController>())
    {
        out["controller"] = {
            {"present", true},
            {"control_range", controller->control_range},
            {"energy_drain_per_sec", controller->energy_drain_per_sec},
        };
    }
    for (auto [entity, allow] : sp::ecs::Query<AllowDroneLink>())
    {
        if (allow.owner != ship) continue;
        json drone = radar_entry(entity, ship, glm::vec2{});
        drone["hull"] = hull_ratio(entity);
        out["available"].push_back(drone);
    }
    return out;
}

json briefing_json(sp::ecs::Entity ship)
{
    json out = json::object();
    out["pages"] = json::array();
    if (auto briefing = ship.getComponent<Briefing>())
    {
        for (auto& page : briefing->pages)
        {
            json entry = {
                {"caption", page.caption},
                {"image", page.image},
                {"audio", page.audio},
                {"duration", page.duration},
            };
            entry["map"] = {
                {"duration", page.map_data.duration},
                {"keyframes", json::array()},
            };
            for (auto& keyframe : page.map_data.keyframes)
            {
                json kf = {
                    {"timestamp", keyframe.timestamp},
                    {"camera_x", keyframe.camera_position.x},
                    {"camera_y", keyframe.camera_position.y},
                    {"zoom", keyframe.zoom},
                    {"entities", json::array()},
                };
                for (auto& entity : keyframe.entities)
                {
                    kf["entities"].push_back({
                        {"id", entity.id},
                        {"x", entity.position.x},
                        {"y", entity.position.y},
                        {"rotation", entity.rotation},
                        {"size", entity.world_size},
                        {"icon", entity.radar_trace_image},
                        {"color", color_string(entity.color)},
                        {"visible", entity.visible},
                        {"label", entity.label},
                    });
                }
                entry["map"]["keyframes"].push_back(kf);
            }
            out["pages"].push_back(entry);
        }
    }
    return out;
}

json database_json()
{
    json out = json::array();
    for (auto [entity, database] : sp::ecs::Query<Database>())
    {
        json entry = {
            {"id", id_of(entity)},
            {"parent", id_of(database.parent)},
            {"name", database.name},
            {"description", database.description},
            {"image", database.image},
            {"key_values", json::array()},
        };
        for (auto& kv : database.key_values)
            entry["key_values"].push_back({{"key", kv.key}, {"value", kv.value}});
        out.push_back(entry);
    }
    return out;
}

json custom_functions_json(sp::ecs::Entity ship)
{
    json out = json::array();
    if (auto functions = ship.getComponent<CustomShipFunctions>())
    {
        for (auto& function : functions->functions)
        {
            json positions = json::array();
            for (auto position : function.crew_positions)
                positions.push_back(crewPositionToString(position));
            const char* type = "info";
            if (function.type == CustomShipFunctions::Function::Type::Button) type = "button";
            if (function.type == CustomShipFunctions::Function::Type::Message) type = "message";
            out.push_back({
                {"name", function.name},
                {"caption", function.caption},
                {"type", type},
                {"positions", positions},
            });
        }
    }
    return out;
}

json faction_json()
{
    json out = json::array();
    for (auto [entity, info] : sp::ecs::Query<FactionInfo>())
    {
        out.push_back({
            {"id", id_of(entity)},
            {"name", info.name},
            {"locale_name", info.locale_name.empty() ? info.name : info.locale_name},
            {"reputation", info.reputation_points},
        });
    }
    return out;
}

json zones_json()
{
    json out = json::array();
    for (auto [entity, zone] : sp::ecs::Query<Zone>())
    {
        json outline = json::array();
        for (auto& point : zone.outline)
            outline.push_back({point.x, point.y});
        out.push_back({
            {"id", id_of(entity)},
            {"label", zone.label},
            {"color", color_string(zone.color)},
            {"fill_color", color_string(zone.fill_color)},
            {"outline", outline},
            {"radius", zone.radius},
        });
        if (out.size() >= 100) break;
    }
    return out;
}

json scientists_json(sp::ecs::Entity ship)
{
    json out = json::object();
    if (auto scanner = ship.getComponent<ScienceScanner>())
    {
        out["scan_target"] = id_of(scanner->scan_target);
        out["delay"] = scanner->delay;
        out["max_delay"] = scanner->max_scanning_delay;
        if (scanner->scan_target)
            out["target"] = entity_details(scanner->scan_target, ship);
    }
    if (auto analysis = ship.getComponent<AnalysisTarget>())
    {
        out["analysis_target"] = id_of(analysis->entity);
        if (analysis->entity)
            out["analysis"] = entity_details(analysis->entity, ship);
    }
    return out;
}

json comms_json(sp::ecs::Entity ship)
{
    json out = json::object();
    auto comms = ship.getComponent<CommsTransmitter>();
    if (!comms)
    {
        out["available"] = false;
        return out;
    }
    out["available"] = true;
    out["state"] = comms_state_name(comms->state);
    out["target"] = id_of(comms->target);
    out["target_name"] = comms->target_name;
    out["incoming_message"] = comms->incomming_message;
    out["open_delay"] = comms->open_delay;
    out["replies"] = json::array();
    for (size_t i = 0; i < comms->script_replies.size(); ++i)
    {
        out["replies"].push_back({
            {"index", static_cast<int>(i)},
            {"message", comms->script_replies[i].message},
        });
    }
    return out;
}

json self_destruct_json(sp::ecs::Entity ship)
{
    json out = json::object();
    if (auto self_destruct = ship.getComponent<SelfDestruct>())
    {
        out["present"] = true;
        out["active"] = self_destruct->active;
        out["countdown"] = self_destruct->countdown;
        out["damage"] = self_destruct->damage;
        out["size"] = self_destruct->size;
        out["codes"] = json::array();
        for (int i = 0; i < SelfDestruct::max_codes; ++i)
        {
            out["codes"].push_back({
                {"index", i},
                {"confirmed", self_destruct->confirmed[i]},
                {"entry_position", crewPositionToString(self_destruct->entry_position[i])},
                {"show_position", crewPositionToString(self_destruct->show_position[i])},
            });
        }
    }
    else
    {
        out["present"] = false;
    }
    return out;
}

json build_state()
{
    json out = json::object();
    out["version"] = 2;
    out["status"] = game_client ? status_name(game_client->getStatus()) : "disconnected";
    out["client_id"] = game_client ? game_client->getClientId() : -1;
    if (game_client && game_client->getStatus() == GameClient::Disconnected)
    {
        const char* error = disconnect_error_name(game_client->getDisconnectReason());
        if (error[0]) out["error"] = error;
    }

    auto ship = my_ship();
    out["ship"] = "";
    out["ship_id"] = id_of(ship);
    if (auto callsign = ship.getComponent<CallSign>())
        out["ship"] = callsign->callsign;

    auto positions = active_positions(my_player_info);
    out["positions"] = positions;
    out["position"] = positions.empty() ? "" : positions.front();
    out["selected_position"] = positions.empty() ? "" : positions.front();
    out["available_positions"] = json::array();
    for (auto& position : allowed_positions(ship))
        out["available_positions"].push_back(position);

    out["ships"] = json::array();
    for (auto [entity, control] : sp::ecs::Query<PlayerControl>())
    {
        json entry = {
            {"id", id_of(entity)},
            {"callsign", ""},
            {"hull", hull_ratio(entity)},
            {"control_code_required", !control.control_code.empty()},
            {"positions", json::array()},
        };
        if (auto callsign = entity.getComponent<CallSign>())
            entry["callsign"] = callsign->callsign;
        for (auto position : control.allowed_positions)
            entry["positions"].push_back(crewPositionToString(position));
        out["ships"].push_back(entry);
    }

    out["players"] = json::array();
    foreach (PlayerInfo, info, player_info_list)
    {
        auto info_positions = active_positions(info);
        json entry = {
            {"client_id", info->client_id},
            {"name", info->name},
            {"position", info_positions.empty() ? "" : info_positions.front()},
            {"positions", info_positions},
            {"is_self", info == my_player_info},
        };
        out["players"].push_back(entry);
    }

    out["hull"] = hull_ratio(ship);
    out["hull_current"] = 0.0f;
    out["hull_max"] = 0.0f;
    if (auto hull = ship.getComponent<Hull>())
    {
        out["hull_current"] = hull->current;
        out["hull_max"] = hull->max;
    }

    out["shields"] = json::object();
    add_shields(out["shields"], ship);
    const json shield_entries = out["shields"]["entries"];
    out["shield_front"] = !shield_entries.empty() ? shield_entries[0]["percentage"].get<float>() : 0.0f;
    out["shield_rear"] = shield_entries.size() > 1 ? shield_entries[1]["percentage"].get<float>() : 0.0f;

    out["energy"] = 0.0f;
    out["energy_max"] = 0.0f;
    if (auto reactor = ship.getComponent<Reactor>())
    {
        out["energy"] = reactor->energy;
        out["energy_max"] = reactor->max_energy;
    }

    out["impulse"] = 0.0f;
    out["impulse_request"] = 0.0f;
    if (auto engine = ship.getComponent<ImpulseEngine>())
    {
        out["impulse"] = engine->actual;
        out["impulse_request"] = engine->request;
        out["impulse_max_forward"] = engine->max_speed_forward;
        out["impulse_max_reverse"] = engine->max_speed_reverse;
    }

    out["warp"] = json::object();
    if (auto warp = ship.getComponent<WarpDrive>())
    {
        out["warp"] = {
            {"present", true},
            {"request", warp->request},
            {"current", warp->current},
            {"max_level", warp->max_level},
            {"charge_time", warp->charge_time},
        };
    }
    else
    {
        out["warp"] = {{"present", false}};
    }

    out["jump"] = json::object();
    if (auto jump = ship.getComponent<JumpDrive>())
    {
        out["jump"] = {
            {"present", true},
            {"charge", jump->charge},
            {"distance", jump->distance},
            {"delay", jump->delay},
            {"min_distance", jump->min_distance},
            {"max_distance", jump->max_distance},
            {"seconds_to_jump", jump->get_seconds_to_jump()},
        };
    }
    else
    {
        out["jump"] = {{"present", false}};
    }

    out["combat_maneuver"] = json::object();
    if (auto combat = ship.getComponent<CombatManeuveringThrusters>())
    {
        out["combat_maneuver"] = {
            {"present", true},
            {"charge", combat->charge},
            {"charge_time", combat->charge_time},
            {"boost", combat->boost.request},
            {"boost_active", combat->boost.active},
            {"strafe", combat->strafe.request},
            {"strafe_active", combat->strafe.active},
        };
    }
    else
    {
        out["combat_maneuver"] = {{"present", false}};
    }

    out["heading"] = 0.0f;
    out["rotation"] = 0.0f;
    out["velocity"] = 0.0f;
    out["velocity_x"] = 0.0f;
    out["velocity_y"] = 0.0f;
    out["angular_velocity"] = 0.0f;
    if (auto transform = ship.getComponent<sp::Transform>())
    {
        out["rotation"] = transform->getRotation();
        out["heading"] = std::fmod(transform->getRotation() + 90.0f, 360.0f);
        if (out["heading"].get<float>() < 0.0f) out["heading"] = out["heading"].get<float>() + 360.0f;
    }
    if (auto physics = ship.getComponent<sp::Physics>())
    {
        auto velocity = physics->getVelocity();
        out["velocity_x"] = velocity.x;
        out["velocity_y"] = velocity.y;
        out["velocity"] = glm::length(velocity);
        out["angular_velocity"] = physics->getAngularVelocity();
    }

    out["alert"] = "normal";
    if (auto control = ship.getComponent<PlayerControl>())
        out["alert"] = alert_name(control->alert_level);

    out["time"] = engine ? engine->getElapsedTime() : 0.0f;
    out["mission_time"] = gameGlobalInfo ? gameGlobalInfo->getMissionTime() : "";
    out["scenario"] = gameGlobalInfo ? gameGlobalInfo->scenario : "";
    out["global_message"] = gameGlobalInfo ? gameGlobalInfo->global_message : "";
    out["global_message_timeout"] = gameGlobalInfo ? gameGlobalInfo->global_message_timeout : 0.0f;
    out["banner"] = gameGlobalInfo ? gameGlobalInfo->banner_string : "";
    out["game_speed"] = engine ? engine->getGameSpeed() : 1.0f;
    out["paused"] = engine && engine->getGameSpeed() == 0.0f;
    out["victory"] = json::object();
    if (gameGlobalInfo)
    {
        if (auto victory = gameGlobalInfo->getVictoryFaction())
        {
            std::string relation = "neutral";
            if (auto my_faction = ship.getComponent<Faction>())
            {
                switch (victory->getRelation(my_faction->entity))
                {
                case FactionRelation::Friendly: relation = "friendly"; break;
                case FactionRelation::Enemy: relation = "enemy"; break;
                case FactionRelation::Neutral: break;
                }
            }
            out["victory"] = {
                {"active", true},
                {"faction", victory->locale_name.empty() ? victory->name : victory->locale_name},
                {"relation", relation},
            };
        }
        else
        {
            out["victory"] = {{"active", false}};
        }
    }

    out["settings"] = json::object();
    if (gameGlobalInfo)
    {
        out["settings"] = {
            {"use_beam_shield_frequencies", gameGlobalInfo->use_beam_shield_frequencies},
            {"use_system_damage", gameGlobalInfo->use_system_damage},
            {"enable_multiple_waypoint_sets", gameGlobalInfo->enable_multiple_waypoint_sets},
            {"enable_waypoint_routes", gameGlobalInfo->enable_waypoint_routes},
            {"use_drone_energy_drain", gameGlobalInfo->use_drone_energy_drain},
            {"missiles_on_long_range_radar", gameGlobalInfo->missiles_on_long_range_radar},
            {"scanning_complexity", static_cast<int>(gameGlobalInfo->scanning_complexity)},
            {"hacking_difficulty", gameGlobalInfo->hacking_difficulty},
        };
    }

    out["systems"] = systems_json(ship);
    out["presence"] = {
        {"impulse", ship.hasComponent<ImpulseEngine>()},
        {"warp", ship.hasComponent<WarpDrive>()},
        {"jump", ship.hasComponent<JumpDrive>()},
        {"maneuvering", ship.hasComponent<ManeuveringThrusters>()},
        {"combat", ship.hasComponent<CombatManeuveringThrusters>()},
        {"docking_port", ship.hasComponent<DockingPort>()},
        {"docking_bay", ship.hasComponent<DockingBay>()},
        {"shields", ship.hasComponent<Shields>()},
        {"reactor", ship.hasComponent<Reactor>()},
        {"coolant", ship.hasComponent<Coolant>()},
        {"long_range_radar", ship.hasComponent<LongRangeRadar>()},
        {"beam_weapons", ship.hasComponent<BeamWeaponSys>()},
        {"missile_tubes", ship.hasComponent<MissileTubes>()},
        {"comms", ship.hasComponent<CommsTransmitter>() || ship.hasComponent<CommsReceiver>()},
        {"drone_controller", ship.hasComponent<DroneController>()},
        {"scan_probe", ship.hasComponent<ScanProbeLauncher>()},
        {"briefing", ship.hasComponent<Briefing>()},
        {"ship_log", ship.hasComponent<ShipLog>()},
    };
    auto mounts = mounts_json(ship);
    out["tubes"] = mounts["tubes"];
    out["beams"] = mounts["beams"];
    out["utility_beams"] = mounts["utility_beams"];
    out["missile_types"] = json::array();
    auto& registry = MissileWeaponDataRegistry::instance();
    auto missile_tubes = ship.getComponent<MissileTubes>();
    for (int i = 0; i < registry.getTypeCount(); ++i)
    {
        out["missile_types"].push_back({
            {"index", i},
            {"name", registry.getLocaleNameForIndex(i)},
            {"icon", registry.getIcon(i)},
            {"storage", missile_tubes && i < MW_MaxTypes ? missile_tubes->storage[i] : 0},
            {"storage_max", missile_tubes && i < MW_MaxTypes ? missile_tubes->storage_max[i] : 0},
            {"player_weapon", registry.isPlayerWeapon(i)},
        });
    }

    out["beam_system"] = json::object();
    if (auto beam = ship.getComponent<BeamWeaponSys>())
    {
        out["beam_system"] = {
            {"frequency", beam->frequency},
            {"frequency_text", frequencyToString(beam->frequency)},
            {"system_target", beam->system_target == ShipSystem::Type::None ? "" : getSystemName(beam->system_target)},
            {"firing_enabled", beam->is_firing_enabled},
        };
    }

    out["coolant"] = json::object();
    if (auto coolant = ship.getComponent<Coolant>())
    {
        out["coolant"] = {
            {"present", true},
            {"max", coolant->max},
            {"max_per_system", coolant->max_coolant_per_system},
            {"auto_levels", coolant->auto_levels},
        };
    }
    else
    {
        out["coolant"] = {{"present", false}};
    }

    out["radar_range"] = 5000.0f;
    out["long_radar_range"] = 30000.0f;
    out["strategic_range"] = 50000.0f;
    if (auto lrr = ship.getComponent<LongRangeRadar>())
    {
        out["radar_range"] = lrr->short_range;
        out["long_radar_range"] = lrr->long_range;
        out["strategic_range"] = std::max(50000.0f, lrr->long_range);
        if (auto sensors = ship.getComponent<SensorsSystem>())
        {
            out["radar_range"] = sensorsScaleShortRange(lrr->short_range, sensors->getSystemEffectiveness());
            out["long_radar_range"] = sensorsScaleLongRange(lrr->long_range, sensors->getSystemEffectiveness());
            out["strategic_range"] = std::max(50000.0f, out["long_radar_range"].get<float>());
        }
    }

    glm::vec2 origin{};
    if (auto transform = ship.getComponent<sp::Transform>())
        origin = transform->getPosition();
    out["radar_origin"] = {{"x", origin.x}, {"y", origin.y}};
    std::string radar_position = positions.empty() ? "" : positions.front();
    RadarVisibility radar_visibility = RadarVisibility::All;
    if (radar_position == "relay" || radar_position == "strategicmap")
        radar_visibility = RadarVisibility::FriendlyShortRange;
    else if (radar_position == "science" || radar_position == "operations")
        radar_visibility = RadarVisibility::Nebula;
    out["radar"] = radar_contacts(ship, origin, out["long_radar_range"].get<float>(),
        radar_visibility, out["radar_range"].get<float>());
    out["waypoints"] = waypoints_json(ship);
    out["ship_log"] = ship_log_json(ship);
    out["custom_functions"] = custom_functions_json(ship);
    out["factions"] = faction_json();
    out["zones"] = zones_json();
    out["radar_blocks"] = json::array();
    for (auto [entity, block, transform] : sp::ecs::Query<RadarBlock, sp::Transform>())
    {
        out["radar_blocks"].push_back({
            {"id", id_of(entity)},
            {"x", transform.getPosition().x},
            {"y", transform.getPosition().y},
            {"range", block.range},
            {"behind", block.behind},
        });
    }
    out["science"] = scientists_json(ship);
    out["comms"] = comms_json(ship);
    out["docking"] = docking_json(ship);
    out["docking_targets"] = json::array();
    if (auto port = ship.getComponent<DockingPort>(); port && port->state == DockingPort::State::NotDocking)
    {
        if (auto my_transform = ship.getComponent<sp::Transform>())
        {
            std::vector<std::pair<float, sp::ecs::Entity>> targets;
            for (auto [entity, bay, transform, physics] : sp::ecs::Query<DockingBay, sp::Transform, sp::Physics>())
            {
                if (entity == ship) continue;
                if (Faction::getRelation(ship, entity) == FactionRelation::Enemy) continue;
                if (port->canDockOn(bay) == DockingStyle::None) continue;
                const float distance = glm::length(transform.getPosition() - my_transform->getPosition());
                if (distance > 1000.0f + std::max(physics.getSize().x, physics.getSize().y)) continue;
                targets.emplace_back(distance, entity);
            }
            std::sort(targets.begin(), targets.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (auto& [distance, entity] : targets)
            {
                out["docking_targets"].push_back({
                    {"id", id_of(entity)},
                    {"callsign", entity.getComponent<CallSign>() ? entity.getComponent<CallSign>()->callsign : std::string()},
                    {"distance", distance},
                });
            }
        }
    }
    out["drones"] = drone_json(ship);
    out["internal_rooms"] = internal_rooms_json(ship);
    out["briefing"] = briefing_json(ship);
    out["self_destruct"] = self_destruct_json(ship);

    out["reputation"] = 0.0f;
    if (ship.hasComponent<Faction>())
        out["reputation"] = Faction::getInfo(ship).reputation_points;

    out["target"] = json::object();
    if (auto target = ship.getComponent<Target>())
    {
        out["target"]["id"] = id_of(target->entity);
        if (target->entity)
            out["target"]["details"] = entity_details(target->entity, ship);
    }

    return out;
}

std::string response(bool ok, const std::string& cmd, const std::string& error = "")
{
    std::string out = std::string("{\"ok\":") + (ok ? "true" : "false")
        + ",\"cmd\":\"" + cmd + "\"";
    if (!ok) out += ",\"error\":\"" + error + "\"";
    out += "}";
    return out;
}

std::optional<sp::ecs::Entity> json_entity(const json& value)
{
    if (value.is_string())
    {
        auto text = value.get<std::string>();
        if (text.empty()) return std::nullopt;
        auto entity = sp::ecs::Entity::fromString(text);
        if (entity) return entity;
    }
    if (value.is_number_integer())
    {
        auto entity = sp::ecs::Entity::forced(value.get<uint32_t>(), 0);
        if (entity) return entity;
    }
    return std::nullopt;
}

std::optional<sp::ecs::Entity> read_entity(const json& input, const char* key)
{
    auto it = input.find(key);
    if (it == input.end()) return std::nullopt;
    return json_entity(*it);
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

std::string handle_command(const std::string& raw)
{
    json input;
    try
    {
        input = json::parse(raw);
    }
    catch (const std::exception&)
    {
        return response(false, "", "invalid-json");
    }
    if (!input.is_object())
        return response(false, "", "invalid-json");

    const std::string cmd = input.value("cmd", "");
    if (cmd.empty())
        return response(false, "", "invalid-json");

    if (cmd == "get_state")
        return build_state().dump();

    if (!game_client || game_client->getStatus() != GameClient::Connected || !my_player_info)
        return response(false, cmd, "not-connected");

    auto ship = my_ship();
    if (!ship && cmd != "ship" && cmd != "position")
        return response(false, cmd, "no-ship");

    if (cmd == "impulse")
    {
        my_player_info->commandImpulse(std::clamp(input.value("value", 0.0f), -1.0f, 1.0f));
        return response(true, cmd);
    }
    if (cmd == "rotate" || cmd == "target_rotation")
    {
        float heading = input.value("value", 0.0f);
        float rotation = std::fmod(heading + 270.0f, 360.0f);
        if (rotation < 0.0f) rotation += 360.0f;
        my_player_info->commandTargetRotation(rotation);
        return response(true, cmd);
    }
    if (cmd == "turn_speed")
    {
        my_player_info->commandTurnSpeed(std::clamp(input.value("value", 0.0f), -1.0f, 1.0f));
        return response(true, cmd);
    }
    if (cmd == "warp")
    {
        my_player_info->commandWarp(static_cast<int>(input.value("value", 0)));
        return response(true, cmd);
    }
    if (cmd == "jump")
    {
        my_player_info->commandJump(input.value("value", 0.0f));
        return response(true, cmd);
    }
    if (cmd == "abort_jump")
    {
        my_player_info->commandAbortJump();
        return response(true, cmd);
    }
    if (cmd == "combat_boost")
    {
        my_player_info->commandCombatManeuverBoost(std::clamp(input.value("value", 0.0f), 0.0f, 1.0f));
        return response(true, cmd);
    }
    if (cmd == "combat_strafe")
    {
        my_player_info->commandCombatManeuverStrafe(std::clamp(input.value("value", 0.0f), -1.0f, 1.0f));
        return response(true, cmd);
    }
    if (cmd == "shields")
    {
        my_player_info->commandSetShields(input.value("value", true));
        return response(true, cmd);
    }
    if (cmd == "power")
    {
        auto system = parse_system(input.value("system", ""));
        if (system == ShipSystem::Type::None) return response(false, cmd, "unsupported");
        my_player_info->commandSetSystemPowerRequest(system, std::clamp(input.value("value", 1.0f), 0.0f, 3.0f));
        return response(true, cmd);
    }
    if (cmd == "coolant")
    {
        auto system = parse_system(input.value("system", ""));
        if (system == ShipSystem::Type::None) return response(false, cmd, "unsupported");
        my_player_info->commandSetSystemCoolantRequest(system, std::max(0.0f, input.value("value", 0.0f)));
        return response(true, cmd);
    }
    if (cmd == "auto_repair")
    {
        my_player_info->commandSetAutoRepair(input.value("value", false));
        return response(true, cmd);
    }
    if (cmd == "fire" || cmd == "fire_tube")
    {
        int tube = input.value("tube", 0);
        auto target = read_entity(input, "target");
        if (target)
            my_player_info->commandFireTubeAtTarget(tube, *target);
        else
            my_player_info->commandFireTube(tube, input.value("target_angle", 0.0f));
        return response(true, cmd);
    }
    if (cmd == "load_tube")
    {
        my_player_info->commandLoadTube(input.value("tube", 0), input.value("missile_type", 0));
        return response(true, cmd);
    }
    if (cmd == "unload_tube")
    {
        my_player_info->commandUnloadTube(input.value("tube", 0));
        return response(true, cmd);
    }
    if (cmd == "beam_frequency")
    {
        my_player_info->commandSetBeamFrequency(input.value("value", 0));
        return response(true, cmd);
    }
    if (cmd == "beam_system")
    {
        const std::string value = input.value("value", "");
        ShipSystem::Type system = ShipSystem::Type::None;
        if (!value.empty())
        {
            system = parse_system(value);
            if (system == ShipSystem::Type::None) return response(false, cmd, "unsupported");
        }
        my_player_info->commandSetBeamSystemTarget(system);
        return response(true, cmd);
    }
    if (cmd == "beam_firing")
    {
        my_player_info->commandSetBeamFiringEnabled(input.value("value", true));
        return response(true, cmd);
    }
    if (cmd == "shield_frequency")
    {
        my_player_info->commandSetShieldFrequency(input.value("value", 0));
        return response(true, cmd);
    }
    if (cmd == "target")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandSetTarget(entity ? *entity : sp::ecs::Entity{});
        my_player_info->commandSetBeamTarget(entity ? *entity : sp::ecs::Entity{});
        my_player_info->commandSetMissileTarget(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "beam_target")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandSetBeamTarget(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "missile_target")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandSetMissileTarget(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "scan_target")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandSetScanTarget(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "analysis_target")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandSetAnalysisTarget(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "comms_target")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandSetCommsTarget(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "hacking_target")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandSetHackingTarget(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "utility_beam_target")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandSetUtilityBeamTarget(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "scan")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandScan(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "scan_done")
    {
        my_player_info->commandScanDone();
        return response(true, cmd);
    }
    if (cmd == "scan_cancel")
    {
        my_player_info->commandScanCancel();
        return response(true, cmd);
    }
    if (cmd == "science_link")
    {
        auto entity = read_entity(input, "value");
        if (entity) my_player_info->commandSetScienceLink(*entity);
        else my_player_info->commandClearScienceLink();
        return response(true, cmd);
    }
    if (cmd == "clear_science_link")
    {
        my_player_info->commandClearScienceLink();
        return response(true, cmd);
    }
    if (cmd == "launch_probe")
    {
        my_player_info->commandLaunchProbe({input.value("x", 0.0f), input.value("y", 0.0f)});
        return response(true, cmd);
    }
    if (cmd == "comms_open")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandOpenTextComm(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "comms_close")
    {
        my_player_info->commandCloseTextComm();
        return response(true, cmd);
    }
    if (cmd == "comms_answer")
    {
        my_player_info->commandAnswerCommHail(input.value("value", false));
        return response(true, cmd);
    }
    if (cmd == "comms_send")
    {
        my_player_info->commandSendComm(input.value("value", 0));
        return response(true, cmd);
    }
    if (cmd == "comms_send_player")
    {
        my_player_info->commandSendCommPlayer(input.value("value", ""));
        return response(true, cmd);
    }
    if (cmd == "waypoint_add")
    {
        my_player_info->commandAddWaypoint({input.value("x", 0.0f), input.value("y", 0.0f)}, input.value("set_id", 1));
        return response(true, cmd);
    }
    if (cmd == "waypoint_remove")
    {
        my_player_info->commandRemoveWaypoint(input.value("index", 0), input.value("set_id", 1));
        return response(true, cmd);
    }
    if (cmd == "waypoint_move")
    {
        my_player_info->commandMoveWaypoint(input.value("index", 0), {input.value("x", 0.0f), input.value("y", 0.0f)}, input.value("set_id", 1));
        return response(true, cmd);
    }
    if (cmd == "waypoint_route")
    {
        my_player_info->commandSetWaypointRoute(input.value("value", false), input.value("set_id", 1));
        return response(true, cmd);
    }
    if (cmd == "dock")
    {
        auto entity = read_entity(input, "value");
        if (entity) my_player_info->commandDock(*entity);
        return response(entity.has_value(), cmd, entity ? "" : "unsupported");
    }
    if (cmd == "undock")
    {
        my_player_info->commandUndock();
        return response(true, cmd);
    }
    if (cmd == "abort_dock")
    {
        my_player_info->commandAbortDock();
        return response(true, cmd);
    }
    if (cmd == "launch_internal")
    {
        auto entity = read_entity(input, "value");
        if (!entity) return response(false, cmd, "unsupported");
        my_player_info->commandLaunchInternal(*entity);
        return response(true, cmd);
    }
    if (cmd == "move_internal")
    {
        auto entity = read_entity(input, "value");
        if (!entity) return response(false, cmd, "unsupported");
        my_player_info->commandMoveInternalToBerth(*entity, input.value("berth", 0));
        return response(true, cmd);
    }
    if (cmd == "cancel_internal_move")
    {
        auto entity = read_entity(input, "value");
        if (!entity) return response(false, cmd, "unsupported");
        my_player_info->commandCancelInternalMove(*entity);
        return response(true, cmd);
    }
    if (cmd == "berth_transfer")
    {
        my_player_info->commandSetBerthTransferDirection(input.value("berth", 0), input.value("direction", 0));
        return response(true, cmd);
    }
    if (cmd == "generate_supply")
    {
        my_player_info->commandGenerateSupplyDrop(input.value("berth", 0));
        return response(true, cmd);
    }
    if (cmd == "self_destruct")
    {
        my_player_info->commandActivateSelfDestruct();
        return response(true, cmd);
    }
    if (cmd == "cancel_self_destruct")
    {
        my_player_info->commandCancelSelfDestruct();
        return response(true, cmd);
    }
    if (cmd == "confirm_destruct")
    {
        my_player_info->commandConfirmDestructCode(input.value("index", 0), input.value("code", 0));
        return response(true, cmd);
    }
    if (cmd == "alert")
    {
        auto value = input.value("value", "normal");
        AlertLevel level = AlertLevel::Normal;
        if (value == "yellow") level = AlertLevel::YellowAlert;
        if (value == "red") level = AlertLevel::RedAlert;
        my_player_info->commandSetAlertLevel(level);
        return response(true, cmd);
    }
    if (cmd == "custom_function")
    {
        my_player_info->commandCustomFunction(input.value("name", ""));
        return response(true, cmd);
    }
    if (cmd == "crew_move")
    {
        auto entity = read_entity(input, "value");
        if (!entity) return response(false, cmd, "unsupported");
        my_player_info->commandCrewSetTargetPosition(*entity, {input.value("x", 0), input.value("y", 0)});
        return response(true, cmd);
    }
    if (cmd == "drone_link")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandSetDroneLink(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "drone_target")
    {
        auto entity = read_entity(input, "value");
        my_player_info->commandDroneSetTarget(entity ? *entity : sp::ecs::Entity{});
        return response(true, cmd);
    }
    if (cmd == "drone_rotate")
    {
        my_player_info->commandDroneTargetRotation(input.value("value", 0.0f));
        return response(true, cmd);
    }
    if (cmd == "drone_impulse")
    {
        my_player_info->commandDroneImpulse(input.value("value", 0.0f));
        return response(true, cmd);
    }
    if (cmd == "drone_warp")
    {
        my_player_info->commandDroneWarp(input.value("value", 0));
        return response(true, cmd);
    }
    if (cmd == "drone_jump")
    {
        my_player_info->commandDroneJump(input.value("value", 0.0f));
        return response(true, cmd);
    }
    if (cmd == "drone_abort_jump")
    {
        my_player_info->commandDroneAbortJump();
        return response(true, cmd);
    }
    if (cmd == "drone_shields")
    {
        my_player_info->commandDroneSetShields(input.value("value", true));
        return response(true, cmd);
    }
    if (cmd == "drone_load_tube")
    {
        my_player_info->commandDroneLoadTube(input.value("tube", 0), input.value("missile_type", 0));
        return response(true, cmd);
    }
    if (cmd == "drone_unload_tube")
    {
        my_player_info->commandDroneUnloadTube(input.value("tube", 0));
        return response(true, cmd);
    }
    if (cmd == "drone_fire_tube")
    {
        my_player_info->commandDroneFireTube(input.value("tube", 0), input.value("target_angle", 0.0f));
        return response(true, cmd);
    }
    if (cmd == "drone_combat_boost")
    {
        my_player_info->commandDroneCombatManeuverBoost(input.value("value", 0.0f));
        return response(true, cmd);
    }
    if (cmd == "drone_combat_strafe")
    {
        my_player_info->commandDroneCombatManeuverStrafe(input.value("value", 0.0f));
        return response(true, cmd);
    }
    if (cmd == "drone_dock")
    {
        auto entity = read_entity(input, "value");
        if (entity) my_player_info->commandDroneDock(*entity);
        return response(entity.has_value(), cmd, entity ? "" : "unsupported");
    }
    if (cmd == "drone_undock")
    {
        my_player_info->commandDroneUndock();
        return response(true, cmd);
    }
    if (cmd == "drone_abort_dock")
    {
        my_player_info->commandDroneAbortDock();
        return response(true, cmd);
    }
    if (cmd == "position")
    {
        auto position = tryParseCrewPosition(input.value("value", ""));
        if (!position) return response(false, cmd, "unsupported");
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
        const std::string value = input.value("value", "");
        if (value.empty()) return response(false, cmd, "unsupported");
        const std::string code = input.value("code", "");
        for (auto [entity, control] : sp::ecs::Query<PlayerControl>())
        {
            auto callsign = entity.getComponent<CallSign>();
            if (entity.toString() == value || (callsign && callsign->callsign == value))
            {
                if (!control.control_code.empty() && control.control_code != code)
                    return response(false, cmd, "control-code");
                my_player_info->last_ship_password = control.control_code;
                my_player_info->commandSetShip(entity);
                return response(true, cmd);
            }
        }
        for (auto [entity, control] : sp::ecs::Query<PlayerControl>())
        {
            auto callsign = entity.getComponent<CallSign>();
            if (callsign && callsign->callsign.find(value) != -1)
            {
                if (!control.control_code.empty() && control.control_code != code)
                    return response(false, cmd, "control-code");
                my_player_info->last_ship_password = control.control_code;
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
    state = build_state().dump();
    return state.c_str();
}

const char* ee_bridge_get_database()
{
    static std::string database;
    database = database_json().dump();
    return database.c_str();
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
