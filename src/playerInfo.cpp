#include "playerInfo.h"
#include <i18n.h>
#include "random.h"
#include "gameGlobalInfo.h"

#include "menus/luaConsole.h"

#include "screens/mainScreen.h"
#include "screens/crewScreen.h"
#include "screens/crew6/helmsScreen.h"
#include "screens/crew6/weaponsScreen.h"
#include "screens/crew6/engineeringScreen.h"
#include "screens/crew6/scienceScreen.h"
#include "screens/crew6/relayScreen.h"
#include "screens/crew4/tacticalScreen.h"
#include "screens/crew4/operationsScreen.h"
#include "screens/crew1/singlePilotScreen.h"
#include "screens/extra/beamWeaponsScreen.h"
#include "screens/extra/missileWeaponsScreen.h"
#include "screens/extra/damcon.h"
#include "screens/extra/powerManagement.h"
#include "screens/extra/databaseScreen.h"
#include "screens/extra/dockingBayScreen.h"
#include "screens/extra/commsScreen.h"
#include "screens/extra/shipLogScreen.h"
#include "screens/extra/radarScreen.h"
#include "screens/extra/probeScreen.h"
#include "screens/extra/targetAnalysisScreen.h"
#include "screens/extra/briefingScreen.h"
#include "screens/extra/droneOperationsScreen.h"
#include "screens/extra/blinkenlightsScreen.h"

#include "screenComponents/mainScreenControls.h"
#include "screenComponents/selfDestructEntry.h"

#include "components/ai.h"
#include "components/analysisTarget.h"
#include "components/beamweapon.h"
#include "components/beamWeaponTarget.h"
#include "components/collision.h"
#include "components/comms.h"
#include "components/coolant.h"
#include "components/customshipfunction.h"
#include "components/drone.h"
#include "components/hacking.h"
#include "components/hackTarget.h"
#include "components/hull.h"
#include "components/impulse.h"
#include "components/internalrooms.h"
#include "components/jumpdrive.h"
#include "components/lifetime.h"
#include "components/maneuveringthrusters.h"
#include "components/missiletubes.h"
#include "components/missileWeaponTarget.h"
#include "components/mounts.h"
#include "components/moveto.h"
#include "components/pickup.h"
#include "components/probe.h"
#include "components/radar.h"
#include "components/reactor.h"
#include "components/rendering.h"
#include "components/scanning.h"
#include "components/selfdestruct.h"
#include "components/shields.h"
#include "components/shiplog.h"
#include "components/target.h"
#include "components/utilityBeam.h"
#include "components/warpdrive.h"

#include "systems/comms.h"
#include "systems/docking.h"
#include "systems/internalcrew.h"
#include "systems/jumpsystem.h"
#include "systems/missilesystem.h"
#include "systems/probe.h"
#include "systems/scanning.h"
#include "systems/selfdestruct.h"

// Ship commands
static const uint16_t CMD_TARGET_ROTATION = 0x0001;
static const uint16_t CMD_IMPULSE = 0x0002;
static const uint16_t CMD_WARP = 0x0003;
static const uint16_t CMD_JUMP = 0x0004;
static const uint16_t CMD_SET_TARGET = 0x0005;
static const uint16_t CMD_LOAD_TUBE = 0x0006;
static const uint16_t CMD_UNLOAD_TUBE = 0x0007;
static const uint16_t CMD_FIRE_TUBE = 0x0008;
static const uint16_t CMD_SET_SHIELDS = 0x0009;
static const uint16_t CMD_SET_MAIN_SCREEN_SETTING = 0x000A; // Overlay is 0x0027
static const uint16_t CMD_SET_MAIN_SCREEN_FIRST_PERSON = 0x0106;
static const uint16_t CMD_SCAN_OBJECT = 0x000B;
static const uint16_t CMD_SCAN_DONE = 0x000C;
static const uint16_t CMD_SCAN_CANCEL = 0x000D;
static const uint16_t CMD_SET_SYSTEM_POWER_REQUEST = 0x000E;
static const uint16_t CMD_SET_SYSTEM_COOLANT_REQUEST = 0x000F;
static const uint16_t CMD_DOCK = 0x0010;
static const uint16_t CMD_UNDOCK = 0x0011;
static const uint16_t CMD_OPEN_TEXT_COMM = 0x0012; // TEXT communication
static const uint16_t CMD_CLOSE_TEXT_COMM = 0x0013;
static const uint16_t CMD_SEND_TEXT_COMM = 0x0014;
static const uint16_t CMD_SEND_TEXT_COMM_PLAYER = 0x0015;
static const uint16_t CMD_ANSWER_COMM_HAIL = 0x0016;
static const uint16_t CMD_SET_AUTO_REPAIR = 0x0017;
static const uint16_t CMD_SET_BEAM_FREQUENCY = 0x0018;
static const uint16_t CMD_SET_BEAM_SYSTEM_TARGET = 0x0019;
static const uint16_t CMD_SET_SHIELD_FREQUENCY = 0x001A;
static const uint16_t CMD_ADD_WAYPOINT = 0x001B;
static const uint16_t CMD_REMOVE_WAYPOINT = 0x001C;
static const uint16_t CMD_MOVE_WAYPOINT = 0x001D;
static const uint16_t CMD_ACTIVATE_SELF_DESTRUCT = 0x001E;
static const uint16_t CMD_CANCEL_SELF_DESTRUCT = 0x001F;
static const uint16_t CMD_CONFIRM_SELF_DESTRUCT = 0x0020;
static const uint16_t CMD_COMBAT_MANEUVER_BOOST = 0x0021;
static const uint16_t CMD_COMBAT_MANEUVER_STRAFE = 0x0022;
static const uint16_t CMD_LAUNCH_PROBE = 0x0023;
static const uint16_t CMD_SET_ALERT_LEVEL = 0x0024;
static const uint16_t CMD_SET_SCIENCE_LINK = 0x0025;
static const uint16_t CMD_ABORT_DOCK = 0x0026;
static const uint16_t CMD_SET_MAIN_SCREEN_OVERLAY = 0x0027;
static const uint16_t CMD_HACKING_FINISHED = 0x0028;
static const uint16_t CMD_CUSTOM_FUNCTION = 0x0029;
static const uint16_t CMD_TURN_SPEED = 0x002A;
static const uint16_t CMD_CREW_SET_TARGET = 0x002B;
static const uint16_t CMD_ABORT_JUMP = 0x002C;

// Drone commands
static const uint16_t CMD_SET_DRONE_LINK = 0x002D;
static const uint16_t CMD_DRONE_TARGET_ROTATION = 0x002E;
static const uint16_t CMD_DRONE_IMPULSE = 0x002F;
static const uint16_t CMD_DRONE_WARP = 0x0030;
static const uint16_t CMD_DRONE_JUMP = 0x0031;
static const uint16_t CMD_DRONE_ABORT_JUMP = 0x0032;
static const uint16_t CMD_DRONE_SET_TARGET = 0x0033;
static const uint16_t CMD_DRONE_SET_SHIELDS = 0x0034;
static const uint16_t CMD_DRONE_LOAD_TUBE = 0x0035;
static const uint16_t CMD_DRONE_UNLOAD_TUBE = 0x0036;
static const uint16_t CMD_DRONE_FIRE_TUBE = 0x0037;
static const uint16_t CMD_DRONE_COMBAT_MANEUVER_BOOST = 0x0038;
static const uint16_t CMD_DRONE_COMBAT_MANEUVER_STRAFE = 0x0039;
static const uint16_t CMD_DRONE_SET_BEAM_FREQUENCY = 0x003A;
static const uint16_t CMD_DRONE_SET_BEAM_SYSTEM_TARGET = 0x003B;
static const uint16_t CMD_SET_AI_ORDER = 0x003C;
static const uint16_t CMD_DRONE_DOCK = 0x003D;
static const uint16_t CMD_DRONE_UNDOCK = 0x003E;
static const uint16_t CMD_DRONE_ABORT_DOCK = 0x003F;

// Target commands
static const uint16_t CMD_SET_BEAM_TARGET = 0x0050;
static const uint16_t CMD_SET_MISSILE_TARGET = 0x0051;
static const uint16_t CMD_SET_COMMS_TARGET = 0x0052;
static const uint16_t CMD_SET_HACKING_TARGET = 0x0053;
static const uint16_t CMD_SET_SCAN_TARGET = 0x0054;
static const uint16_t CMD_SET_UTILITY_BEAM_TARGET = 0x0055;
static const uint16_t CMD_SET_BEAM_FIRING_ENABLED = 0x0056;

// Science/Target analysis commands
static const uint16_t CMD_SET_ANALYSIS_TARGET = 0x0040;

// Docking bay commands
static const uint16_t CMD_LAUNCH_INTERNAL = 0x0041;
static const uint16_t CMD_MOVE_INTERNAL_TO_BERTH = 0x0042;
static const uint16_t CMD_SET_BERTH_TRANSFER_DIRECTION = 0x0043;
static const uint16_t CMD_TRANSFER_MISSILE = 0x0044;
static const uint16_t CMD_TRANSFER_PROBE = 0x0045;
static const uint16_t CMD_GENERATE_SUPPLY_DROP = 0x0046;
static const uint16_t CMD_CANCEL_INTERNAL_MOVE = 0x0047;

// Utility beam commands
static const uint16_t CMD_SET_UTILITY_BEAM = 0x0048;
static const uint16_t CMD_SET_CUSTOM_UTILITY_BEAM_MODE = 0x0049;
static const uint16_t CMD_SET_UTILITY_BEAM_DIRECTION = 0x004A;
static const uint16_t CMD_SET_UTILITY_BEAM_ARC = 0x004B;
static const uint16_t CMD_SET_UTILITY_BEAM_RANGE = 0x004C;
static const uint16_t CMD_SET_UTILITY_BEAM_TURRET_LOCK = 0x004F;

// Waypoint commands
static const uint16_t CMD_SET_WAYPOINT_ROUTE = 0x004D;

// Probe control commands
static const uint16_t CMD_PROBE_TARGET_ROTATION = 0x004E;

// Pre-ship commands
static const uint16_t CMD_UPDATE_CREW_POSITION = 0x0101;
static const uint16_t CMD_UPDATE_SHIP_ID = 0x0102;
static const uint16_t CMD_UPDATE_MAIN_SCREEN = 0x0103;
static const uint16_t CMD_UPDATE_MAIN_SCREEN_CONTROL = 0x0104;
static const uint16_t CMD_UPDATE_NAME = 0x0105;
// static const uint16_t CMD_SET_MAIN_SCREEN_FIRST_PERSON = 0x0106; set in ship commands above

P<PlayerInfo> my_player_info;
sp::ecs::Entity my_spaceship;
PVector<PlayerInfo> player_info_list;

REGISTER_MULTIPLAYER_CLASS(PlayerInfo, "PlayerInfo");

PlayerInfo::PlayerInfo()
: MultiplayerObject("PlayerInfo")
{
    registerMemberReplication(&client_id);
    registerMemberReplication(&crew_positions);
    registerMemberReplication(&ship);
    registerMemberReplication(&name);
    registerMemberReplication(&main_screen);
    registerMemberReplication(&main_screen_control);
    registerMemberReplication(&scan_target_ack_sequence);
    registerMemberReplication(&scan_target_ack_revision);
    registerMemberReplication(&target_ack_sequence);
    registerMemberReplication(&target_ack_revision);
    registerMemberReplication(&beam_target_ack_sequence);
    registerMemberReplication(&beam_target_ack_revision);
    registerMemberReplication(&missile_target_ack_sequence);
    registerMemberReplication(&missile_target_ack_revision);

    player_info_list.push_back(this);
}

void PlayerInfo::reset()
{
    ship = {};
    main_screen_control = 0;
    last_ship_password = "";
}

// Return the total number of positions populated by this player.
int PlayerInfo::countTotalPlayerPositions()
{
    if (crew_positions.empty()) return 0;

    int count = 0;
    for (auto monitor : crew_positions)
        for ([[maybe_unused]] auto position : monitor) count++;

    return count;
}

// Return the total number of positions populated by this player.
int PlayerInfo::countPlayerPositionsOnMonitor(int monitor)
{
    if (crew_positions.empty()) return 0;

    int count = 0;
    for ([[maybe_unused]] auto position : crew_positions[monitor]) count++;

    return count;
}

bool PlayerInfo::hasPosition(CrewPosition cp)
{
    for (auto cps : crew_positions) if (cps.has(cp)) return true;

    return false;
}

bool PlayerInfo::isOnlyMainScreen(int monitor_index)
{
    if (!(main_screen & (1 << monitor_index))) return false;

    if (crew_positions.size() <= static_cast<size_t>(monitor_index))
        return true;

    return crew_positions[monitor_index].mask == 0;
}

// Client-side functions to send a command to the server.
void PlayerInfo::commandTargetRotation(float target)
{
    target = fmodf(target + 360.0f, 360.0f);
    sp::io::DataBuffer packet;
    packet << CMD_TARGET_ROTATION << target;
    sendClientCommand(packet);
}

void PlayerInfo::commandTurnSpeed(float turnSpeed)
{
    sp::io::DataBuffer packet;
    packet << CMD_TURN_SPEED << turnSpeed;
    sendClientCommand(packet);
}

void PlayerInfo::commandImpulse(float target)
{
    sp::io::DataBuffer packet;
    packet << CMD_IMPULSE << target;
    sendClientCommand(packet);
}

void PlayerInfo::commandWarp(int target)
{
    sp::io::DataBuffer packet;
    packet << CMD_WARP << target;
    sendClientCommand(packet);
}

void PlayerInfo::commandJump(float distance)
{
    sp::io::DataBuffer packet;
    packet << CMD_JUMP << distance;
    sendClientCommand(packet);
}

void PlayerInfo::commandAbortJump()
{
    sp::io::DataBuffer packet;
    packet << CMD_ABORT_JUMP;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetTarget(sp::ecs::Entity target, uint32_t request_sequence)
{
    sp::io::DataBuffer packet;

    if (target) packet << CMD_SET_TARGET << target << request_sequence;
    else packet << CMD_SET_TARGET << sp::ecs::Entity() << request_sequence;

    sendClientCommand(packet);
}

void PlayerInfo::commandSetAnalysisTarget(sp::ecs::Entity target)
{
    sp::io::DataBuffer packet;

    if (target) packet << CMD_SET_ANALYSIS_TARGET << target;
    else packet << CMD_SET_ANALYSIS_TARGET << sp::ecs::Entity();

    sendClientCommand(packet);
}

void PlayerInfo::commandSetBeamTarget(sp::ecs::Entity target, uint32_t request_sequence)
{
    sp::io::DataBuffer packet;

    if (target) packet << CMD_SET_BEAM_TARGET << target << request_sequence;
    else packet << CMD_SET_BEAM_TARGET << sp::ecs::Entity() << request_sequence;

    sendClientCommand(packet);
}

void PlayerInfo::commandSetMissileTarget(sp::ecs::Entity target, uint32_t request_sequence)
{
    sp::io::DataBuffer packet;

    if (target) packet << CMD_SET_MISSILE_TARGET << target << request_sequence;
    else packet << CMD_SET_MISSILE_TARGET << sp::ecs::Entity() << request_sequence;

    sendClientCommand(packet);
}

void PlayerInfo::commandSetCommsTarget(sp::ecs::Entity target)
{
    sp::io::DataBuffer packet;

    if (target) packet << CMD_SET_COMMS_TARGET << target;
    else packet << CMD_SET_COMMS_TARGET << sp::ecs::Entity();

    sendClientCommand(packet);
}

void PlayerInfo::commandSetHackingTarget(sp::ecs::Entity target)
{
    sp::io::DataBuffer packet;

    if (target) packet << CMD_SET_HACKING_TARGET << target;
    else packet << CMD_SET_HACKING_TARGET << sp::ecs::Entity();

    sendClientCommand(packet);
}

void PlayerInfo::commandSetScanTarget(sp::ecs::Entity target, uint32_t request_sequence)
{
    sp::io::DataBuffer packet;

    if (target) packet << CMD_SET_SCAN_TARGET << target << request_sequence;
    else packet << CMD_SET_SCAN_TARGET << sp::ecs::Entity() << request_sequence;

    sendClientCommand(packet);
}

void PlayerInfo::commandSetUtilityBeamTarget(sp::ecs::Entity target)
{
    sp::io::DataBuffer packet;

    if (target) packet << CMD_SET_UTILITY_BEAM_TARGET << target;
    else packet << CMD_SET_UTILITY_BEAM_TARGET << sp::ecs::Entity();

    sendClientCommand(packet);
}

void PlayerInfo::commandLoadTube(uint32_t tube_number, int missileType)
{
    sp::io::DataBuffer packet;
    packet << CMD_LOAD_TUBE << tube_number << missileType;
    sendClientCommand(packet);
}

void PlayerInfo::commandUnloadTube(uint32_t tube_number)
{
    sp::io::DataBuffer packet;
    packet << CMD_UNLOAD_TUBE << tube_number;
    sendClientCommand(packet);
}

void PlayerInfo::commandFireTube(uint32_t tube_number, float missile_target_angle)
{
    sp::io::DataBuffer packet;
    packet << CMD_FIRE_TUBE << tube_number << missile_target_angle;
    sendClientCommand(packet);
}

void PlayerInfo::commandFireTubeAtTarget(uint32_t tube_number, sp::ecs::Entity target)
{
    if (!target) return;

    auto mounts = ship.getComponent<Mounts>();
    if (!mounts) return;

    int missile_index = 0;
    Mount* found_mount = nullptr;

    for (auto& m : mounts->mounts)
    {
        if (m.type == MountType::MissileWeapon)
        {
            if (missile_index == static_cast<int>(tube_number))
            {
                found_mount = &m;
                break;
            }

            missile_index++;
        }
    }

    if (!found_mount) return;

    float target_angle = MissileSystem::calculateFiringSolution(ship, *found_mount, target);
    if (target_angle == std::numeric_limits<float>::infinity())
    {
        if (auto transform = ship.getComponent<sp::Transform>())
            target_angle = transform->getRotation() + found_mount->direction;
    }

    commandFireTube(tube_number, target_angle);
}

void PlayerInfo::commandTransferMissile(sp::ecs::Entity target, int missile_type, int quantity)
{
    sp::io::DataBuffer packet;
    packet << CMD_TRANSFER_MISSILE << target << missile_type << quantity;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetShields(bool enabled)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_SHIELDS << enabled;
    sendClientCommand(packet);
}

void PlayerInfo::commandMainScreenSetting(MainScreenSetting mainScreen)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_MAIN_SCREEN_SETTING << mainScreen;
    sendClientCommand(packet);
}

void PlayerInfo::commandMainScreenFirstPerson(bool enabled)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_MAIN_SCREEN_FIRST_PERSON << enabled;
    sendClientCommand(packet);
}

void PlayerInfo::commandMainScreenOverlay(MainScreenOverlay mainScreen)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_MAIN_SCREEN_OVERLAY << mainScreen;
    sendClientCommand(packet);
}

void PlayerInfo::commandScan(sp::ecs::Entity object, sp::ecs::Entity scan_source)
{
    sp::io::DataBuffer packet;
    packet << CMD_SCAN_OBJECT << object << scan_source;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetSystemPowerRequest(ShipSystem::Type system, float power_request)
{
    sp::io::DataBuffer packet;
    auto sys = ShipSystem::get(ship, system);
    if (sys) sys->power_request = power_request;
    packet << CMD_SET_SYSTEM_POWER_REQUEST << system << power_request;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetSystemCoolantRequest(ShipSystem::Type system, float coolant_request)
{
    sp::io::DataBuffer packet;
    auto sys = ShipSystem::get(ship, system);
    if (sys) sys->coolant_request = coolant_request;
    packet << CMD_SET_SYSTEM_COOLANT_REQUEST << system << coolant_request;
    sendClientCommand(packet);
}

void PlayerInfo::commandDock(sp::ecs::Entity object)
{
    if (!object) return;

    sp::io::DataBuffer packet;
    packet << CMD_DOCK << object;
    sendClientCommand(packet);
}

void PlayerInfo::commandUndock()
{
    sp::io::DataBuffer packet;
    packet << CMD_UNDOCK;
    sendClientCommand(packet);
}

void PlayerInfo::commandLaunchInternal(sp::ecs::Entity entity)
{
    if (!entity) return;

    sp::io::DataBuffer packet;
    packet << CMD_LAUNCH_INTERNAL << entity;
    sendClientCommand(packet);
}

void PlayerInfo::commandMoveInternalToBerth(sp::ecs::Entity entity, int berth_index)
{
    if (!entity) return;

    sp::io::DataBuffer packet;
    packet << CMD_MOVE_INTERNAL_TO_BERTH << entity << static_cast<int32_t>(berth_index);
    sendClientCommand(packet);
}

void PlayerInfo::commandCancelInternalMove(sp::ecs::Entity entity)
{
    if (!entity) return;

    sp::io::DataBuffer packet;
    packet << CMD_CANCEL_INTERNAL_MOVE << entity;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetBerthTransferDirection(int berth_index, int direction)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_BERTH_TRANSFER_DIRECTION << static_cast<int32_t>(berth_index) << static_cast<int32_t>(direction);
    sendClientCommand(packet);
}

void PlayerInfo::commandGenerateSupplyDrop(int berth_index)
{
    sp::io::DataBuffer packet;
    packet << CMD_GENERATE_SUPPLY_DROP << static_cast<int32_t>(berth_index);
    sendClientCommand(packet);
}

void PlayerInfo::commandAbortDock()
{
    sp::io::DataBuffer packet;
    packet << CMD_ABORT_DOCK;
    sendClientCommand(packet);
}

void PlayerInfo::commandOpenTextComm(sp::ecs::Entity obj)
{
    if (!obj) return;

    sp::io::DataBuffer packet;
    packet << CMD_OPEN_TEXT_COMM << obj;
    sendClientCommand(packet);
}

void PlayerInfo::commandCloseTextComm()
{
    sp::io::DataBuffer packet;
    packet << CMD_CLOSE_TEXT_COMM;
    sendClientCommand(packet);
}

void PlayerInfo::commandAnswerCommHail(bool awnser)
{
    sp::io::DataBuffer packet;
    packet << CMD_ANSWER_COMM_HAIL << awnser;
    sendClientCommand(packet);
}

void PlayerInfo::commandSendComm(uint8_t index)
{
    sp::io::DataBuffer packet;
    packet << CMD_SEND_TEXT_COMM << index;
    sendClientCommand(packet);
}

void PlayerInfo::commandSendCommPlayer(string message)
{
    sp::io::DataBuffer packet;
    packet << CMD_SEND_TEXT_COMM_PLAYER << message;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetAutoRepair(bool enabled)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_AUTO_REPAIR << enabled;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetBeamFrequency(int32_t frequency)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_BEAM_FREQUENCY << frequency;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetBeamSystemTarget(ShipSystem::Type system)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_BEAM_SYSTEM_TARGET << system;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetBeamFiringEnabled(bool enabled)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_BEAM_FIRING_ENABLED << enabled;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetShieldFrequency(int32_t frequency)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_SHIELD_FREQUENCY << frequency;
    sendClientCommand(packet);
}

void PlayerInfo::commandAddWaypoint(glm::vec2 position, int32_t set_id)
{
    sp::io::DataBuffer packet;
    packet << CMD_ADD_WAYPOINT << position << set_id;
    sendClientCommand(packet);
}

void PlayerInfo::commandRemoveWaypoint(int32_t index, int32_t set_id)
{
    sp::io::DataBuffer packet;
    packet << CMD_REMOVE_WAYPOINT << index << set_id;
    sendClientCommand(packet);
}

void PlayerInfo::commandMoveWaypoint(int32_t index, glm::vec2 position, int32_t set_id)
{
    sp::io::DataBuffer packet;
    packet << CMD_MOVE_WAYPOINT << index << position << set_id;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetWaypointRoute(bool is_route, int32_t set_id)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_WAYPOINT_ROUTE << is_route << set_id;
    sendClientCommand(packet);
}

void PlayerInfo::commandActivateSelfDestruct()
{
    sp::io::DataBuffer packet;
    packet << CMD_ACTIVATE_SELF_DESTRUCT;
    sendClientCommand(packet);
}

void PlayerInfo::commandCancelSelfDestruct()
{
    sp::io::DataBuffer packet;
    packet << CMD_CANCEL_SELF_DESTRUCT;
    sendClientCommand(packet);
}

void PlayerInfo::commandConfirmDestructCode(int8_t index, uint32_t code)
{
    sp::io::DataBuffer packet;
    packet << CMD_CONFIRM_SELF_DESTRUCT << index << code;
    sendClientCommand(packet);
}

void PlayerInfo::commandCombatManeuverBoost(float amount)
{
    auto combat = ship.getComponent<CombatManeuveringThrusters>();
    if (!combat) return;

    combat->boost.request = amount;
    sp::io::DataBuffer packet;
    packet << CMD_COMBAT_MANEUVER_BOOST << amount;
    sendClientCommand(packet);
}

void PlayerInfo::commandCombatManeuverStrafe(float amount)
{
    auto combat = ship.getComponent<CombatManeuveringThrusters>();
    if (!combat) return;

    combat->strafe.request = amount;
    sp::io::DataBuffer packet;
    packet << CMD_COMBAT_MANEUVER_STRAFE << amount;
    sendClientCommand(packet);
}

void PlayerInfo::commandLaunchProbe(glm::vec2 target_position)
{
    sp::io::DataBuffer packet;
    packet << CMD_LAUNCH_PROBE << target_position;
    sendClientCommand(packet);
}

void PlayerInfo::commandTransferProbe(sp::ecs::Entity target, int quantity)
{
    sp::io::DataBuffer packet;
    packet << CMD_TRANSFER_PROBE << target << quantity;
    sendClientCommand(packet);
}

void PlayerInfo::commandScanDone()
{
    sp::io::DataBuffer packet;
    packet << CMD_SCAN_DONE;
    sendClientCommand(packet);
}

void PlayerInfo::commandScanCancel()
{
    sp::io::DataBuffer packet;
    packet << CMD_SCAN_CANCEL;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetAlertLevel(AlertLevel level)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_ALERT_LEVEL << level;
    sendClientCommand(packet);
}

void PlayerInfo::commandHackingFinished(sp::ecs::Entity target, ShipSystem::Type target_system)
{
    sp::io::DataBuffer packet;
    packet << CMD_HACKING_FINISHED << target << target_system;
    sendClientCommand(packet);
}

void PlayerInfo::commandCustomFunction(string name)
{
    sp::io::DataBuffer packet;
    packet << CMD_CUSTOM_FUNCTION << name;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetScienceLink(sp::ecs::Entity probe)
{
    if (!probe)
    {
        LOG(Warning, "[playerinfo] commandSetScienceLink received a null or invalid ScanProbe, so no command was sent.");
        return;
    }

    sp::io::DataBuffer packet;
    packet << CMD_SET_SCIENCE_LINK << probe;
    sendClientCommand(packet);
}

void PlayerInfo::commandClearScienceLink()
{
    sp::io::DataBuffer packet;

    // Clear target.
    packet << CMD_SET_SCIENCE_LINK << sp::ecs::Entity{};
    sendClientCommand(packet);
}

void PlayerInfo::commandProbeTargetRotation(float target)
{
    sp::io::DataBuffer packet;
    packet << CMD_PROBE_TARGET_ROTATION << target;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetCrewPosition(int monitor_index, CrewPosition position, bool active)
{
    sp::io::DataBuffer packet;
    packet << CMD_UPDATE_CREW_POSITION << static_cast<uint32_t>(monitor_index) << position << active;
    sendClientCommand(packet);

    if (crew_positions.size() <= size_t(monitor_index))
        crew_positions.resize(monitor_index + 1);

    if (active) crew_positions[monitor_index].add(position);
    else crew_positions[monitor_index].remove(position);

    if (auto pc = ship.getComponent<PlayerControl>())
        crew_positions[monitor_index].mask &= pc->allowed_positions.mask;
}

void PlayerInfo::commandSetShip(sp::ecs::Entity entity)
{
    sp::io::DataBuffer packet;
    packet << CMD_UPDATE_SHIP_ID << entity;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetMainScreen(int monitor_index, bool enabled)
{
    sp::io::DataBuffer packet;
    packet << CMD_UPDATE_MAIN_SCREEN << static_cast<uint32_t>(monitor_index) << enabled;
    sendClientCommand(packet);

    if (enabled) main_screen |= (1 << monitor_index);
    else main_screen &=~(1 << monitor_index);
}

void PlayerInfo::commandSetMainScreenControl(int monitor_index, bool control)
{
    sp::io::DataBuffer packet;
    packet << CMD_UPDATE_MAIN_SCREEN_CONTROL << static_cast<uint32_t>(monitor_index) << control;
    sendClientCommand(packet);

    if (control) main_screen_control |= (1 << monitor_index);
    else main_screen_control &=~(1 << monitor_index);
}

void PlayerInfo::commandSetName(const string& name)
{
    sp::io::DataBuffer packet;
    packet << CMD_UPDATE_NAME << name;
    sendClientCommand(packet);

    this->name = name;
}

void PlayerInfo::commandCrewSetTargetPosition(sp::ecs::Entity crew, glm::ivec2 position)
{
    sp::io::DataBuffer packet;
    packet << CMD_CREW_SET_TARGET << crew << position;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetUtilityBeam(bool enabled)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_UTILITY_BEAM << enabled;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetCustomUtilityBeamMode(string name)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_CUSTOM_UTILITY_BEAM_MODE << name;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetUtilityBeamDirection(float direction)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_UTILITY_BEAM_DIRECTION << direction;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetUtilityBeamArc(float arc)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_UTILITY_BEAM_ARC << arc;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetUtilityBeamRange(float range)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_UTILITY_BEAM_RANGE << range;
    sendClientCommand(packet);
}
void PlayerInfo::commandSetUtilityBeamTurretLock(bool locked)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_UTILITY_BEAM_TURRET_LOCK << locked;
    sendClientCommand(packet);
}
void PlayerInfo::commandSetDroneLink(sp::ecs::Entity drone)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_DRONE_LINK << drone;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneTargetRotation(float target)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_TARGET_ROTATION << target;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneImpulse(float target)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_IMPULSE << target;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneWarp(int target)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_WARP << target;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneJump(float distance)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_JUMP << distance;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneAbortJump()
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_ABORT_JUMP;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneSetTarget(sp::ecs::Entity target)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_SET_TARGET << target;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneSetShields(bool enabled)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_SET_SHIELDS << enabled;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneLoadTube(uint32_t tube_number, int type)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_LOAD_TUBE << tube_number << type;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneUnloadTube(uint32_t tube_number)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_UNLOAD_TUBE << tube_number;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneFireTube(uint32_t tube_number, float missile_target_angle)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_FIRE_TUBE << tube_number << missile_target_angle;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneCombatManeuverBoost(float amount)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_COMBAT_MANEUVER_BOOST << amount;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneCombatManeuverStrafe(float strafe)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_COMBAT_MANEUVER_STRAFE << strafe;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneSetBeamFrequency(int32_t frequency)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_SET_BEAM_FREQUENCY << frequency;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneSetBeamSystemTarget(ShipSystem::Type system)
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_SET_BEAM_SYSTEM_TARGET << system;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneDock(sp::ecs::Entity object)
{
    if (!object) return;

    sp::io::DataBuffer packet;
    packet << CMD_DRONE_DOCK << object;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneUndock()
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_UNDOCK;
    sendClientCommand(packet);
}

void PlayerInfo::commandDroneAbortDock()
{
    sp::io::DataBuffer packet;
    packet << CMD_DRONE_ABORT_DOCK;
    sendClientCommand(packet);
}

void PlayerInfo::commandSetAIOrder(sp::ecs::Entity entity, AIOrder order, sp::ecs::Entity order_target)
{
    sp::io::DataBuffer packet;
    packet << CMD_SET_AI_ORDER << entity << order << order_target;
    sendClientCommand(packet);
}

static sp::ecs::Entity sanitizeWeaponTarget(sp::ecs::Entity target)
{
    if (auto hull = target.getComponent<Hull>())
        if (!hull->targetable) return {};
    return target;
}

void PlayerInfo::onReceiveClientCommand(int32_t client_id, sp::io::DataBuffer& packet)
{
    if (client_id != this->client_id) return;

    uint16_t command;
    uint32_t monitor_index;
    bool active;
    packet >> command;

    switch (command)
    {
    case CMD_TARGET_ROTATION:
        {
            float f;
            packet >> f;

            if (auto thrusters = ship.getComponent<ManeuveringThrusters>())
            {
                thrusters->stop();
                thrusters->target = f;
            }
        }
        break;
    case CMD_TURN_SPEED:
        {
            float f;
            packet >> f;

            if (auto thrusters = ship.getComponent<ManeuveringThrusters>())
            {
                thrusters->stop();
                thrusters->rotation_request = f;
            }
        }
        break;
    case CMD_IMPULSE:
        {
            if (auto engine = ship.getComponent<ImpulseEngine>())
                packet >> engine->request;
            else
            {
                float f;
                packet >> f;
            }
        }
        break;
    case CMD_WARP:
        {
            if (auto warp = ship.getComponent<WarpDrive>())
                packet >> warp->request;
            else
            {
                int i;
                packet >> i;
            }
        }
        break;
    case CMD_JUMP:
        {
            float distance;
            packet >> distance;

            JumpSystem::initializeJump(ship, distance);
        }
        break;
    case CMD_ABORT_JUMP:
        JumpSystem::abortJump(ship);
        break;
    case CMD_SET_TARGET:
        {
            sp::ecs::Entity target;
            uint32_t request_sequence;
            packet >> target >> request_sequence;
            target = sanitizeWeaponTarget(target);

            auto& generic_target = ship.getOrAddComponent<Target>();
            generic_target.setEntity(target);
            auto& beam_target = ship.getOrAddComponent<BeamWeaponTarget>();
            beam_target.setEntity(target);
            auto& missile_target = ship.getOrAddComponent<MissileWeaponTarget>();
            missile_target.setEntity(target);
            if (request_sequence != 0)
            {
                target_ack_sequence = request_sequence;
                target_ack_revision = generic_target.revision;
                beam_target_ack_sequence = request_sequence;
                beam_target_ack_revision = beam_target.revision;
                missile_target_ack_sequence = request_sequence;
                missile_target_ack_revision = missile_target.revision;
            }
        }
        break;
    case CMD_SET_ANALYSIS_TARGET:
        {
            sp::ecs::Entity target;
            packet >> target;

            ship.getOrAddComponent<AnalysisTarget>().entity = target;
        }
        break;
    case CMD_SET_BEAM_TARGET:
        {
            sp::ecs::Entity target;
            uint32_t request_sequence;
            packet >> target >> request_sequence;

            auto& beam_target = ship.getOrAddComponent<BeamWeaponTarget>();
            beam_target.setEntity(sanitizeWeaponTarget(target));
            if (request_sequence != 0)
            {
                beam_target_ack_sequence = request_sequence;
                beam_target_ack_revision = beam_target.revision;
            }
        }
        break;
    case CMD_SET_MISSILE_TARGET:
        {
            sp::ecs::Entity target;
            uint32_t request_sequence;
            packet >> target >> request_sequence;

            auto& missile_target = ship.getOrAddComponent<MissileWeaponTarget>();
            missile_target.setEntity(sanitizeWeaponTarget(target));
            if (request_sequence != 0)
            {
                missile_target_ack_sequence = request_sequence;
                missile_target_ack_revision = missile_target.revision;
            }
        }
        break;
    case CMD_SET_COMMS_TARGET:
        {
            sp::ecs::Entity target;
            packet >> target;

            // Don't let the client's target selection overwrite the target of
            // an active hail or open channel and break comms.
            if (auto ct = ship.getComponent<CommsTransmitter>())
            {
                switch (ct->state)
                {
                case CommsTransmitter::State::Inactive:
                case CommsTransmitter::State::ChannelBroken:
                case CommsTransmitter::State::ChannelClosed:
                case CommsTransmitter::State::ChannelFailed:
                    ct->target = target;
                    break;
                default:
                    break;
                }
            }
        }
        break;
    case CMD_SET_HACKING_TARGET:
        {
            sp::ecs::Entity target;
            packet >> target;

            ship.getOrAddComponent<HackTarget>().entity = target;
        }
        break;
    case CMD_SET_SCAN_TARGET:
        {
            sp::ecs::Entity target;
            uint32_t request_sequence;
            packet >> target >> request_sequence;

            if (auto scanner = ship.getComponent<ScienceScanner>())
            {
                scanner->setTarget(target);
                if (request_sequence != 0)
                {
                    scan_target_ack_sequence = request_sequence;
                    scan_target_ack_revision = scanner->target_revision;
                }
            }
        }
        break;
    case CMD_SET_UTILITY_BEAM_TARGET:
        {
            sp::ecs::Entity target;
            packet >> target;

            if (auto ub = ship.getComponent<UtilityBeam>())
                ub->effect_target_entity = target;
        }
        break;
    case CMD_LOAD_TUBE:
        {
            uint32_t tube_number;
            int type;
            packet >> tube_number >> type;

            if (auto mounts = ship.getComponent<Mounts>())
            {
                int missile_index = 0;

                for (auto& m : mounts->mounts)
                {
                    if (m.type == MountType::MissileWeapon)
                    {
                        if (missile_index == static_cast<int>(tube_number))
                        {
                            MissileSystem::startLoad(ship, m, type);
                            break;
                        }

                        missile_index++;
                    }
                }
            }
        }
        break;
    case CMD_UNLOAD_TUBE:
        {
            uint32_t tube_number;
            packet >> tube_number;

            if (auto mounts = ship.getComponent<Mounts>())
            {
                int missile_index = 0;

                for (auto& m : mounts->mounts)
                {
                    if (m.type == MountType::MissileWeapon)
                    {
                        if (missile_index == static_cast<int>(tube_number))
                        {
                            MissileSystem::startUnload(ship, m);
                            break;
                        }

                        missile_index++;
                    }
                }
            }
        }
        break;
    case CMD_FIRE_TUBE:
        {
            uint32_t tube_number;
            float missile_target_angle;
            packet >> tube_number >> missile_target_angle;

            if (auto mounts = ship.getComponent<Mounts>())
            {
                int missile_index = 0;

                for (auto& m : mounts->mounts)
                {
                    if (m.type == MountType::MissileWeapon)
                    {
                        if (missile_index == static_cast<int>(tube_number))
                        {
                            sp::ecs::Entity target;

                            if (auto mt = ship.getComponent<MissileWeaponTarget>())
                                target = mt->entity;
                            else if (auto t = ship.getComponent<Target>())
                                target = t->entity;

                            MissileSystem::fire(ship, m, missile_target_angle, target);
                            break;
                        }

                        missile_index++;
                    }
                }
            }
        }
        break;
    case CMD_TRANSFER_MISSILE:
        {
            sp::ecs::Entity target;
            int type;
            int quantity;
            packet >> target >> type >> quantity;

            auto my_missile_tubes = ship.getComponent<MissileTubes>();

            if (quantity != 0 && target && my_missile_tubes)
            {
                auto target_missile_tubes = target.getComponent<MissileTubes>();
                auto target_pickup = target.getComponent<PickupCallback>();

                if (target_missile_tubes || target_pickup)
                {
                    // To player:
                    if (quantity < 0 && my_missile_tubes->storage[type] < my_missile_tubes->storage_max[type])
                    {
                        const int available_space = my_missile_tubes->storage_max[type] - my_missile_tubes->storage[type];
                        quantity = std::abs(quantity);

                        if (target_missile_tubes && target_missile_tubes->storage[type] > 0)
                        {
                            quantity = std::min({quantity, available_space, target_missile_tubes->storage[type]});
                            my_missile_tubes->storage[type] += quantity;
                            target_missile_tubes->storage[type] -= quantity;
                        }
                        else if (target_pickup && target_pickup->give_missile[type] > 0)
                        {
                            quantity = std::min({quantity, available_space, target_pickup->give_missile[type]});
                            my_missile_tubes->storage[type] += quantity;
                            target_pickup->give_missile[type] -= quantity;
                        }
                    }
                    // To target:
                    else if (quantity > 0 && my_missile_tubes->storage[type] > 0)
                    {
                        if (target_missile_tubes && target_missile_tubes->storage[type] < target_missile_tubes->storage_max[type])
                        {
                            quantity = std::min({quantity, target_missile_tubes->storage_max[type] - target_missile_tubes->storage[type], my_missile_tubes->storage[type]});
                            my_missile_tubes->storage[type] -= quantity;
                            target_missile_tubes->storage[type] += quantity;
                        }
                        else if (target_pickup)
                        {
                            quantity = std::min(quantity, my_missile_tubes->storage[type]);
                            my_missile_tubes->storage[type] -= quantity;
                            target_pickup->give_missile[type] += quantity;
                        }
                    }
                }
            }
        }
        break;
    case CMD_TRANSFER_PROBE:
        {
            sp::ecs::Entity target;
            int quantity;
            packet >> target >> quantity;

            auto my_launcher = ship.getComponent<ScanProbeLauncher>();

            if (quantity != 0 && target && my_launcher)
            {
                auto target_launcher = target.getComponent<ScanProbeLauncher>();
                auto target_pickup = target.getComponent<PickupCallback>();

                if (target_launcher || target_pickup)
                {
                    // To player:
                    if (quantity < 0 && my_launcher->stock < my_launcher->max)
                    {
                        const int available_space = my_launcher->max - my_launcher->stock;
                        quantity = std::abs(quantity);

                        if (target_launcher && target_launcher->stock > 0)
                        {
                            quantity = std::min({quantity, available_space, target_launcher->stock});
                            my_launcher->stock += quantity;
                            target_launcher->stock -= quantity;
                        }
                        else if (target_pickup && target_pickup->give_probe > 0)
                        {
                            quantity = std::min({quantity, available_space, target_pickup->give_probe});
                            my_launcher->stock += quantity;
                            target_pickup->give_probe -= quantity;
                        }
                    }
                    // To target:
                    else if (quantity > 0 && my_launcher->stock > 0)
                    {
                        if (target_launcher && target_launcher->stock < target_launcher->max)
                        {
                            quantity = std::min({quantity, target_launcher->max - target_launcher->stock, my_launcher->stock});
                            my_launcher->stock -= quantity;
                            target_launcher->stock += quantity;
                        }
                        else if (target_pickup)
                        {
                            quantity = std::min(quantity, my_launcher->stock);
                            my_launcher->stock -= quantity;
                            target_pickup->give_probe += quantity;
                        }
                    }
                }
            }
        }
        break;
    case CMD_SET_SHIELDS:
        {
            bool active;
            packet >> active;

            if (auto shields = ship.getComponent<Shields>())
            {
                if (shields->calibration_delay <= 0.0f && active != shields->active)
                {
                    shields->active = active;
                    // TODO: Theme these
                    gameGlobalInfo->playSoundOnMainScreen(ship, active
                        ? "sfx/shield_up.wav"
                        : "sfx/shield_down.wav"
                    );
                }
            }
        }
        break;
    case CMD_SET_MAIN_SCREEN_SETTING:
        {
            MainScreenSetting mss;
            packet >> mss;

            if (auto pc = ship.getComponent<PlayerControl>())
                pc->main_screen_setting = mss;
        }
        break;
    case CMD_SET_MAIN_SCREEN_FIRST_PERSON:
        {
            bool active;
            packet >> active;

            if (auto pc = ship.getComponent<PlayerControl>())
                pc->main_screen_first_person = active;
        }
        break;
    case CMD_SET_MAIN_SCREEN_OVERLAY:
        {
            MainScreenOverlay mso;
            packet >> mso;

            if (auto pc = ship.getComponent<PlayerControl>())
                pc->main_screen_overlay = mso;
        }
        break;
    case CMD_SCAN_OBJECT:
        {
            sp::ecs::Entity e;
            sp::ecs::Entity source;
            packet >> e >> source;

            if (auto scanner = ship.getComponent<ScienceScanner>())
            {
                scanner->delay = scanner->max_scanning_delay;
                scanner->setTarget(e);
                scanner->scan_target = e;

                if (source) scanner->source = source;
                else scanner->source = ship;

                // Fire onScanInitiated callback
                if (auto ss = e.getComponent<ScanState>())
                {
                    if (ss->on_scan_initiated)
                        LuaConsole::checkResult(ss->on_scan_initiated.call<void>(e, ship, scanner->source));
                }
            }
        }
        break;
    case CMD_SCAN_DONE:
        ScanningSystem::scanningFinished(ship);
        break;
    case CMD_SCAN_CANCEL:
        if (auto scanner = ship.getComponent<ScienceScanner>())
        {
            // Fire onScanCancelled callback
            if (scanner->scan_target)
            {
                if (auto ss = scanner->scan_target.getComponent<ScanState>())
                {
                    if (ss->on_scan_cancelled)
                        LuaConsole::checkResult(ss->on_scan_cancelled.call<void>(scanner->scan_target, ship, scanner->source));
                }
            }

            scanner->scan_target = {};
            scanner->delay = 0.0f;
        }
        break;
    case CMD_SET_SYSTEM_POWER_REQUEST:
        {
            ShipSystem::Type system;
            float request;
            packet >> system >> request;

            if (auto sys = ShipSystem::get(ship, system))
                sys->power_request = std::clamp(request, 0.0f, 3.0f);
        }
        break;
    case CMD_SET_SYSTEM_COOLANT_REQUEST:
        {
            ShipSystem::Type system;
            float request;
            packet >> system >> request;

            if (auto coolant = ship.getComponent<Coolant>())
            {
                if (auto sys = ShipSystem::get(ship, system))
                    sys->coolant_request = std::clamp(request, 0.0f, std::min(Coolant::max_per_system, coolant->max));
            }
        }
        break;
    case CMD_DOCK:
        {
            sp::ecs::Entity target;
            packet >> target;
            if (target) DockingSystem::requestDock(ship, target);
        }
        break;
    case CMD_UNDOCK:
        DockingSystem::requestUndock(ship);
        break;
    case CMD_LAUNCH_INTERNAL:
        {
            sp::ecs::Entity internal_entity;
            packet >> internal_entity;
            if (internal_entity)
            {
                // Verify the entity is actually docked in this ship's bay.
                if (auto port = internal_entity.getComponent<DockingPort>())
                {
                    if (port->target == ship && port->state == DockingPort::State::Docked)
                        DockingSystem::requestUndock(internal_entity);
                }
            }
        }
        break;
    case CMD_MOVE_INTERNAL_TO_BERTH:
        {
            sp::ecs::Entity internal_entity;
            int32_t berth_index;
            packet >> internal_entity >> berth_index;

            if (internal_entity)
            {
                // Verify the entity is actually docked in this ship's bay.
                if (auto port = internal_entity.getComponent<DockingPort>())
                {
                    if (port->target == ship && port->state == DockingPort::State::Docked)
                    {
                        // Verify berth index is valid.
                        if (auto bay = ship.getComponent<DockingBay>())
                        {
                            if (berth_index >= 0 && berth_index < static_cast<int32_t>(bay->berths.size()))
                                DockingSystem::assignInternalEntityToBerth(internal_entity, berth_index);
                        }
                    }
                }
            }
        }
        break;
    case CMD_CANCEL_INTERNAL_MOVE:
        {
            sp::ecs::Entity internal_entity;
            packet >> internal_entity;

            if (internal_entity)
            {
                // Verify the entity is actually docked in this ship's bay.
                if (auto port = internal_entity.getComponent<DockingPort>())
                {
                    if (port->target == ship && port->state == DockingPort::State::Docked)
                        DockingSystem::cancelInternalEntityMove(internal_entity);
                }
            }
        }
        break;
    case CMD_SET_BERTH_TRANSFER_DIRECTION:
        {
            int32_t berth_index;
            int32_t direction_int;
            packet >> berth_index >> direction_int;

            // Verify berth index is valid.
            if (auto bay = ship.getComponent<DockingBay>())
            {
                if (berth_index >= 0 && berth_index < static_cast<int32_t>(bay->berths.size()))
                {
                    // Verify direction is valid
                    if (direction_int >= static_cast<int32_t>(DockingBay::Berth::TransferDirection::ToCarrier)
                        && direction_int <= static_cast<int32_t>(DockingBay::Berth::TransferDirection::ToDocked))
                    {
                        bay->berths[berth_index].transfer_direction = static_cast<DockingBay::Berth::TransferDirection>(direction_int);
                    }
                }
            }
        }
        break;
    case CMD_GENERATE_SUPPLY_DROP:
        {
            int32_t berth_index;
            packet >> berth_index;

            // TODO: Either make resilient or replace with manual reconstruction
            auto result = gameGlobalInfo->main_scenario_script->call<sp::ecs::Entity>("SupplyDrop");

            if (result.isOk())
            {
                auto supply_drop = result.value();
                float carrier_radius = 200.0f;
                float supply_drop_radius = 50.0f;
                auto carrier_physics = ship.getComponent<sp::Physics>();
                auto supply_drop_physics = supply_drop.getComponent<sp::Physics>();

                // Get lengthwise radius so we can find our own rear end.
                if (carrier_physics) carrier_radius = carrier_physics->getSize().y;
                if (supply_drop_physics) supply_drop_radius = supply_drop_physics->getSize().y;

                // When launched, drop it behind us.
                if (auto port = supply_drop.getComponent<DockingPort>())
                    port->docked_offset = {-(carrier_radius + supply_drop_radius + 10.0f), 0.0f};

                // Move supply drop to the berth.
                if (!DockingSystem::moveEntityToInternalBay(supply_drop, ship, berth_index))
                {
                    LOG(Warning, "[playerinfo] Supply drop couldn't be moved to supply berth ", berth_index, " and was destroyed.");
                    supply_drop.destroy();
                }
            }
            else
                LOG(Error, "[playerinfo] Failed to create SupplyDrop() via Lua: ", result.error());
        }
        break;
    case CMD_ABORT_DOCK:
        DockingSystem::abortDock(ship);
        break;
    case CMD_OPEN_TEXT_COMM:
        {
            sp::ecs::Entity target;
            packet >> target;

            CommsSystem::openTo(ship, target);
        }
        break;
    case CMD_CLOSE_TEXT_COMM:
        CommsSystem::close(ship);
        break;
    case CMD_ANSWER_COMM_HAIL:
        {
            bool answer = false;
            packet >> answer;

            CommsSystem::answer(ship, answer);
        }
        break;
    case CMD_SEND_TEXT_COMM:
        {
            uint8_t index;
            packet >> index;

            CommsSystem::selectScriptReply(ship, index);
        }
        break;
    case CMD_SEND_TEXT_COMM_PLAYER:
        {
            string message;
            packet >> message;

            CommsSystem::textReply(ship, message);
        }
        break;
    case CMD_SET_AUTO_REPAIR:
        {
            bool auto_repair_enabled = false;
            packet >> auto_repair_enabled;

            if (auto ir = ship.getComponent<InternalRooms>())
                ir->auto_repair_enabled = auto_repair_enabled;
        }
        break;
    case CMD_SET_BEAM_FREQUENCY:
        {
            int32_t new_frequency;
            packet >> new_frequency;

            if (auto beam_weapons = ship.getComponent<BeamWeaponSys>())
                beam_weapons->setFrequency(new_frequency);
        }
        break;
    case CMD_SET_BEAM_SYSTEM_TARGET:
        {
            ShipSystem::Type system;
            packet >> system;

            if (auto beamweapons = ship.getComponent<BeamWeaponSys>())
                beamweapons->system_target = (ShipSystem::Type)std::clamp(static_cast<int>(system), -1, static_cast<int>(ShipSystem::COUNT - 1));
        }
        break;
    case CMD_SET_BEAM_FIRING_ENABLED:
        {
            bool enabled;
            packet >> enabled;

            if (auto beamweapons = ship.getComponent<BeamWeaponSys>())
                beamweapons->is_firing_enabled = enabled;
        }
        break;
    case CMD_SET_SHIELD_FREQUENCY:
        {
            int32_t new_frequency;
            packet >> new_frequency;

            if (auto shields = ship.getComponent<Shields>())
            {
                if (shields->calibration_delay <= 0.0f && new_frequency != shields->frequency)
                {
                    shields->frequency = new_frequency;
                    shields->calibration_delay = shields->calibration_time;
                    shields->active = false;
                    shields->frequency = std::clamp(shields->frequency, 0, BeamWeaponSys::max_frequency);
                }
            }
        }
        break;
    case CMD_ADD_WAYPOINT:
        {
            glm::vec2 position{};
            int32_t set_id = 1;
            packet >> position >> set_id;

            if (auto wp = ship.getComponent<Waypoints>())
                wp->addNew(position, set_id);
        }
        break;
    case CMD_REMOVE_WAYPOINT:
        {
            int32_t id;
            int32_t set_id = 1;
            packet >> id >> set_id;

            if (auto wp = ship.getComponent<Waypoints>())
                wp->remove(id, set_id);
        }
        break;
    case CMD_MOVE_WAYPOINT:
        {
            int32_t id;
            glm::vec2 position{};
            int32_t set_id = 1;
            packet >> id >> position >> set_id;

            if (auto wp = ship.getComponent<Waypoints>())
                wp->move(id, position, set_id);
        }
        break;
    case CMD_SET_WAYPOINT_ROUTE:
        {
            bool is_route;
            int32_t set_id = 1;
            packet >> is_route >> set_id;

            if (auto wp = ship.getComponent<Waypoints>())
                wp->setRoute(is_route, set_id);
        }
        break;
    case CMD_ACTIVATE_SELF_DESTRUCT:
        SelfDestructSystem::activate(ship);
        break;
    case CMD_CANCEL_SELF_DESTRUCT:
        if (auto self_destruct = ship.getComponent<SelfDestruct>())
        {
            if (self_destruct->countdown <= 0.0f)
                self_destruct->active = false;
        }
        break;
    case CMD_CONFIRM_SELF_DESTRUCT:
        {
            int8_t index;
            uint32_t code;
            packet >> index >> code;

            if (auto self_destruct = ship.getComponent<SelfDestruct>())
            {
                if (index >= 0 && index < SelfDestruct::max_codes && self_destruct->code[index] == code && self_destruct->active)
                    self_destruct->confirmed[index] = true;
            }
        }
        break;
    case CMD_COMBAT_MANEUVER_BOOST:
        {
            float request_amount;
            packet >> request_amount;

            if (auto combat = ship.getComponent<CombatManeuveringThrusters>())
                combat->boost.request = request_amount;
        }
        break;
    case CMD_COMBAT_MANEUVER_STRAFE:
        {
            float request_amount;
            packet >> request_amount;

            if (auto combat = ship.getComponent<CombatManeuveringThrusters>())
                combat->strafe.request = request_amount;
        }
        break;
    case CMD_LAUNCH_PROBE:
        {
            glm::vec2 target{};
            packet >> target;

            ProbeSystem::launch(ship, target);
        }
        break;
    case CMD_PROBE_TARGET_ROTATION:
        {
            float f;
            packet >> f;

            if (auto rl = ship.getComponent<RadarLink>())
            {
                if (auto thrusters = rl->linked_entity.getComponent<ManeuveringThrusters>())
                {
                    thrusters->stop();
                    thrusters->target = f;
                }
            }
        }
        break;
    case CMD_SET_ALERT_LEVEL:
        {
            AlertLevel al;
            packet >> al;

            if (auto ps = ship.getComponent<PlayerControl>())
                ps->alert_level = al;
        }
        break;
    case CMD_SET_SCIENCE_LINK:
        {
            // Capture previously linked probe, if there is one.
            sp::ecs::Entity target;
            packet >> target;

            // TODO: Check if this probe is ours
            if (auto rl = ship.getComponent<RadarLink>())
            {
                auto old = rl->linked_entity;
                if (rl->on_unlink && old)
                    LuaConsole::checkResult(rl->on_unlink.call<void>(ship, old));

                rl->linked_entity = target;
                if (rl->on_link && target)
                    LuaConsole::checkResult(rl->on_link.call<void>(ship, target));
            }
        }
        break;
    case CMD_HACKING_FINISHED:
        {
            sp::ecs::Entity target;
            ShipSystem::Type target_system;
            packet >> target >> target_system;

            if (auto hd = ship.getComponent<HackingDevice>())
            {
                auto sys = ShipSystem::get(target, target_system);
                if (sys)
                    sys->hacked_level = std::min(1.0f, sys->hacked_level + hd->effectiveness);
            }
        }
        break;
    case CMD_CUSTOM_FUNCTION:
        {
            string name;
            packet >> name;

            if (auto csf = ship.getComponent<CustomShipFunctions>())
            {
                for (auto& f : csf->functions)
                {
                    if (f.name == name)
                    {
                        if (f.type == CustomShipFunctions::Function::Type::Button)
                        {
                            auto cb = f.callback;
                            cb.call<void>();
                        }
                        else if (f.type == CustomShipFunctions::Function::Type::Message)
                        {
                            auto cb = f.callback;
                            cb.call<void>();
                            csf->functions.erase(std::remove_if(csf->functions.begin(), csf->functions.end(), [name](const CustomShipFunctions::Function& f) { return f.name == name; }), csf->functions.end());
                            csf->functions_dirty = true;
                        }

                        break;
                    }
                }
            }
        }
        break;

    case CMD_UPDATE_CREW_POSITION:
        {
            CrewPosition position;
            packet >> monitor_index >> position >> active;

            if (crew_positions.size() <= size_t(monitor_index))
                crew_positions.resize(monitor_index + 1);

            if (active) crew_positions[monitor_index].add(position);
            else crew_positions[monitor_index].remove(position);

            if (auto pc = ship.getComponent<PlayerControl>())
                crew_positions[monitor_index].mask &= pc->allowed_positions.mask;
        }
        break;
    case CMD_UPDATE_SHIP_ID:
        packet >> ship;

        if (auto pc = ship.getComponent<PlayerControl>())
        {
            for (auto& cps : crew_positions)
                cps.mask &= pc->allowed_positions.mask;
        }

        break;
    case CMD_UPDATE_MAIN_SCREEN:
        packet >> monitor_index >> active;

        if (active) main_screen |= (1 << monitor_index);
        else main_screen &=~(1 << monitor_index);

        break;
    case CMD_UPDATE_MAIN_SCREEN_CONTROL:
        packet >> monitor_index >> active;

        if (active) main_screen_control |= (1 << monitor_index);
        else main_screen_control &=~(1 << monitor_index);

        break;
    case CMD_UPDATE_NAME:
        packet >> name;
        break;

    case CMD_CREW_SET_TARGET:
        {
            sp::ecs::Entity crew;
            glm::ivec2 position;
            packet >> crew >> position;

            if (auto ic = crew.getComponent<InternalCrew>())
            {
                if (!internalCrewIsCellOccupied(ic->ship, position, crew))
                    ic->target_position = position;
            }
        }
        break;
    case CMD_SET_UTILITY_BEAM:
        {
            bool active;
            packet >> active;

            if (auto mounts = ship.getComponent<Mounts>())
            {
                for (auto& m : mounts->mounts)
                {
                    if (m.type == MountType::UtilityBeam)
                    {
                        m.active = active;
                        mounts->mounts_dirty = true;
                        break;
                    }
                }
            }
        }
        break;
    case CMD_SET_CUSTOM_UTILITY_BEAM_MODE:
        {
            string name;
            packet >> name;

            if (auto mounts = ship.getComponent<Mounts>())
            {
                for (auto& m : mounts->mounts)
                {
                    if (m.type == MountType::UtilityBeam)
                    {
                        m.custom_beam_mode = name;
                        mounts->mounts_dirty = true;
                        break;
                    }
                }
            }
        }
        break;
    case CMD_SET_UTILITY_BEAM_DIRECTION:
        {
            float f;
            packet >> f;

            if (auto mounts = ship.getComponent<Mounts>())
            {
                for (auto& m : mounts->mounts)
                {
                    if (m.type == MountType::UtilityBeam)
                    {
                        // Limit the aim to the turret arc minus the beam arc, so
                        // the beam's arc always stays within the turret's swing.
                        if (m.turret_arc > 0.0f)
                        {
                            const float aim_swing = std::max(0.0f, (m.turret_arc - m.arc) * 0.5f);
                            f = std::clamp(f, m.turret_direction - aim_swing, m.turret_direction + aim_swing);
                        }
                        m.direction = f;
                        mounts->mounts_dirty = true;
                        break;
                    }
                }
            }
        }
        break;
    case CMD_SET_UTILITY_BEAM_ARC:
        {
            float f;
            packet >> f;

            if (auto mounts = ship.getComponent<Mounts>())
            {
                for (auto& m : mounts->mounts)
                {
                    if (m.type == MountType::UtilityBeam)
                    {
                        utilityBeamSetArcAndAdjustRange(m, f);
                        mounts->mounts_dirty = true;
                        break;
                    }
                }
            }
        }
        break;
    case CMD_SET_UTILITY_BEAM_RANGE:
        {
            float f;
            packet >> f;

            if (auto mounts = ship.getComponent<Mounts>())
            {
                for (auto& m : mounts->mounts)
                {
                    if (m.type == MountType::UtilityBeam)
                    {
                        utilityBeamSetRangeAndAdjustArc(m, f);
                        mounts->mounts_dirty = true;
                        break;
                    }
                }
            }
        }
        break;
    case CMD_SET_UTILITY_BEAM_TURRET_LOCK:
        {
            bool locked;
            packet >> locked;

            if (auto mounts = ship.getComponent<Mounts>())
            {
                for (auto& m : mounts->mounts)
                {
                    if (m.type == MountType::UtilityBeam)
                    {
                        m.turret_locked = locked;
                        mounts->mounts_dirty = true;
                        break;
                    }
                }
            }
        }
        break;
    case CMD_SET_DRONE_LINK:
        {
            sp::ecs::Entity drone;
            packet >> drone;

            auto dc = ship.getComponent<DroneController>();
            if (!dc) break;

            if (!drone)
            {
                ship.removeComponent<DroneLink>();
                break;
            }

            auto adl = drone.getComponent<AllowDroneLink>();
            if (!adl || adl->owner != ship) break;

            auto ship_transform = ship.getComponent<sp::Transform>();
            auto drone_transform = drone.getComponent<sp::Transform>();
            if (!ship_transform || !drone_transform) break;

            float range = dc->control_range;

            if (auto sensors = ship.getComponent<SensorsSystem>())
                range *= sensors->getSystemEffectiveness();

            if (glm::length(drone_transform->getPosition() - ship_transform->getPosition()) > range)
                break;

            ship.getOrAddComponent<DroneLink>().linked_drone = drone;
        }
        break;
    case CMD_DRONE_TARGET_ROTATION:
        {
            float f;
            packet >> f;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                if (auto thrusters = dl->linked_drone.getComponent<ManeuveringThrusters>())
                {
                    thrusters->stop();
                    thrusters->target = f;
                }
            }
        }
        break;
    case CMD_DRONE_IMPULSE:
        {
            float f;
            packet >> f;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                if (auto engine = dl->linked_drone.getComponent<ImpulseEngine>())
                    engine->request = f;
            }
        }
        break;
    case CMD_DRONE_WARP:
        {
            int level;
            packet >> level;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                if (auto warp = dl->linked_drone.getComponent<WarpDrive>())
                    warp->request = level;
            }
        }
        break;
    case CMD_DRONE_JUMP:
        {
            float distance;
            packet >> distance;

            if (auto dl = ship.getComponent<DroneLink>())
                JumpSystem::initializeJump(dl->linked_drone, distance);
        }
        break;
    case CMD_DRONE_ABORT_JUMP:
        {
            if (auto dl = ship.getComponent<DroneLink>())
                JumpSystem::abortJump(dl->linked_drone);
        }
        break;
    case CMD_DRONE_SET_TARGET:
        {
            sp::ecs::Entity target;
            packet >> target;

            if (auto dl = ship.getComponent<DroneLink>())
                dl->linked_drone.getOrAddComponent<Target>().setEntity(sanitizeWeaponTarget(target));
        }
        break;
    case CMD_DRONE_SET_SHIELDS:
        {
            bool active;
            packet >> active;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                auto shields = dl->linked_drone.getComponent<Shields>();
                if (shields && shields->calibration_delay <= 0.0f && active != shields->active)
                {
                    shields->active = active;
                    // TODO: Figure out drone SFX, if necessary.
                    // if (active)
                    //     gameGlobalInfo->playSoundOnMainScreen(dl->linked_drone, "sfx/shield_up.wav");
                    // else
                    //     gameGlobalInfo->playSoundOnMainScreen(dl->linked_drone, "sfx/shield_down.wav");
                }
            }
        }
        break;
    case CMD_DRONE_LOAD_TUBE:
        {
            uint32_t tube_number;
            int type;
            packet >> tube_number >> type;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                if (auto mounts = dl->linked_drone.getComponent<Mounts>())
                {
                    int missile_index = 0;

                    for (auto& m : mounts->mounts)
                    {
                        if (m.type == MountType::MissileWeapon)
                        {
                            if (missile_index == static_cast<int>(tube_number))
                            {
                                MissileSystem::startLoad(dl->linked_drone, m, type);
                                break;
                            }

                            missile_index++;
                        }
                    }
                }
            }
        }
        break;
    case CMD_DRONE_UNLOAD_TUBE:
        {
            uint32_t tube_number;
            packet >> tube_number;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                if (auto mounts = dl->linked_drone.getComponent<Mounts>())
                {
                    int missile_index = 0;

                    for (auto& m : mounts->mounts)
                    {
                        if (m.type == MountType::MissileWeapon)
                        {
                            if (missile_index == static_cast<int>(tube_number))
                            {
                                MissileSystem::startUnload(dl->linked_drone, m);
                                break;
                            }

                            missile_index++;
                        }
                    }
                }
            }
        }
        break;
    case CMD_DRONE_FIRE_TUBE:
        {
            uint32_t tube_number;
            float missile_target_angle;
            packet >> tube_number >> missile_target_angle;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                if (auto mounts = dl->linked_drone.getComponent<Mounts>())
                {
                    int missile_index = 0;

                    for (auto& m : mounts->mounts)
                    {
                        if (m.type == MountType::MissileWeapon)
                        {
                            if (missile_index == static_cast<int>(tube_number))
                            {
                                sp::ecs::Entity target;

                                if (auto t = dl->linked_drone.getComponent<Target>())
                                    target = t->entity;

                                MissileSystem::fire(dl->linked_drone, m, missile_target_angle, target);
                                break;
                            }

                            missile_index++;
                        }
                    }
                }
            }
        }
        break;
    case CMD_DRONE_COMBAT_MANEUVER_BOOST:
        {
            float amount;
            packet >> amount;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                if (auto combat = dl->linked_drone.getComponent<CombatManeuveringThrusters>())
                    combat->boost.request = amount;
            }
        }
        break;
    case CMD_DRONE_COMBAT_MANEUVER_STRAFE:
        {
            float strafe;
            packet >> strafe;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                if (auto combat = dl->linked_drone.getComponent<CombatManeuveringThrusters>())
                    combat->strafe.request = strafe;
            }
        }
        break;
    case CMD_DRONE_SET_BEAM_FREQUENCY:
        {
            int32_t frequency;
            packet >> frequency;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                if (auto beams = dl->linked_drone.getComponent<BeamWeaponSys>())
                    beams->setFrequency(frequency);
            }
        }
        break;
    case CMD_DRONE_SET_BEAM_SYSTEM_TARGET:
        {
            ShipSystem::Type system;
            packet >> system;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                if (auto beams = dl->linked_drone.getComponent<BeamWeaponSys>())
                    beams->system_target = (ShipSystem::Type)std::clamp(static_cast<int>(system), -1, static_cast<int>(ShipSystem::COUNT - 1));
            }
        }
        break;
    case CMD_DRONE_DOCK:
        {
            sp::ecs::Entity target;
            packet >> target;

            if (auto dl = ship.getComponent<DroneLink>())
            {
                if (target)
                    DockingSystem::requestDock(dl->linked_drone, target);
            }
        }
        break;
    case CMD_DRONE_UNDOCK:
        {
            if (auto dl = ship.getComponent<DroneLink>())
                DockingSystem::requestUndock(dl->linked_drone);
        }
        break;
    case CMD_DRONE_ABORT_DOCK:
        {
            if (auto dl = ship.getComponent<DroneLink>())
                DockingSystem::abortDock(dl->linked_drone);
        }
        break;
    case CMD_SET_AI_ORDER:
        {
            sp::ecs::Entity entity;
            AIOrder order;
            sp::ecs::Entity order_target;
            packet >> entity >> order >> order_target;

            if (auto ai = entity.getComponent<AIController>())
            {
                ai->orders = order;
                if (order == AIOrder::DefendLocation)
                {
                    if (auto transform = entity.getComponent<sp::Transform>())
                        ai->order_target_location = transform->getPosition();
                }
                else if (order == AIOrder::Dock || order == AIOrder::DefendTarget)
                    ai->order_target = order_target;
                else if (order == AIOrder::Roaming)
                    ai->order_target_location = {0.0f, 0.0f};
            }
        }
        break;
    }
}

GuiCanvas* PlayerInfo::spawnUI(int monitor_index, RenderLayer* render_layer)
{
    GuiCanvas* result = nullptr;
    if (my_player_info->isOnlyMainScreen(monitor_index))
        result = new ScreenMainScreen(render_layer);
    else
    {
        CrewScreen* screen = new CrewScreen(render_layer, bool(main_screen & (1 << monitor_index)));
        result = screen;
        auto container = screen->getTabContainer();
        CrewPositions cps;

        if (crew_positions.size() > size_t(monitor_index))
            cps = crew_positions[monitor_index];

        // 6/5-player crew
        if (cps.has(CrewPosition::helmsOfficer))
            screen->addStationTab(new HelmsScreen(container), CrewPosition::helmsOfficer, getCrewPositionName(CrewPosition::helmsOfficer), getCrewPositionIcon(CrewPosition::helmsOfficer));
        if (cps.has(CrewPosition::weaponsOfficer))
            screen->addStationTab(new WeaponsScreen(container), CrewPosition::weaponsOfficer, getCrewPositionName(CrewPosition::weaponsOfficer), getCrewPositionIcon(CrewPosition::weaponsOfficer));
        if (cps.has(CrewPosition::engineering))
            screen->addStationTab(new EngineeringScreen(container), CrewPosition::engineering, getCrewPositionName(CrewPosition::engineering), getCrewPositionIcon(CrewPosition::engineering));
        if (cps.has(CrewPosition::scienceOfficer))
            screen->addStationTab(new ScienceScreen(container), CrewPosition::scienceOfficer, getCrewPositionName(CrewPosition::scienceOfficer), getCrewPositionIcon(CrewPosition::scienceOfficer));
        if (cps.has(CrewPosition::relayOfficer))
            screen->addStationTab(new RelayScreen(container, true), CrewPosition::relayOfficer, getCrewPositionName(CrewPosition::relayOfficer), getCrewPositionIcon(CrewPosition::relayOfficer));

        // 4/3-player crew
        if (cps.has(CrewPosition::tacticalOfficer))
            screen->addStationTab(new TacticalScreen(container), CrewPosition::tacticalOfficer, getCrewPositionName(CrewPosition::tacticalOfficer), getCrewPositionIcon(CrewPosition::tacticalOfficer));
        if (cps.has(CrewPosition::engineeringPlus))
            screen->addStationTab(new EngineeringScreen(container, CrewPosition::engineeringPlus), CrewPosition::engineeringPlus, getCrewPositionName(CrewPosition::engineeringPlus), getCrewPositionIcon(CrewPosition::engineeringPlus));
        if (cps.has(CrewPosition::operationsOfficer))
            screen->addStationTab(new OperationScreen(container), CrewPosition::operationsOfficer, getCrewPositionName(CrewPosition::operationsOfficer), getCrewPositionIcon(CrewPosition::operationsOfficer));

        // 1-player crew
        if (cps.has(CrewPosition::singlePilot))
            screen->addStationTab(new SinglePilotScreen(container), CrewPosition::singlePilot, getCrewPositionName(CrewPosition::singlePilot), getCrewPositionIcon(CrewPosition::singlePilot));

        // Split weapons screens
        if (cps.has(CrewPosition::beamWeaponsOfficer))
            screen->addStationTab(new BeamWeaponsScreen(container), CrewPosition::beamWeaponsOfficer, getCrewPositionName(CrewPosition::beamWeaponsOfficer), getCrewPositionIcon(CrewPosition::beamWeaponsOfficer));
        if (cps.has(CrewPosition::missileWeaponsOfficer))
            screen->addStationTab(new MissileWeaponsScreen(container), CrewPosition::missileWeaponsOfficer, getCrewPositionName(CrewPosition::missileWeaponsOfficer), getCrewPositionIcon(CrewPosition::missileWeaponsOfficer));

        // Extra screens
        if (cps.has(CrewPosition::damageControl))
            screen->addStationTab(new DamageControlScreen(container), CrewPosition::damageControl, getCrewPositionName(CrewPosition::damageControl), getCrewPositionIcon(CrewPosition::damageControl));
        if (cps.has(CrewPosition::powerManagement))
            screen->addStationTab(new PowerManagementScreen(container), CrewPosition::powerManagement, getCrewPositionName(CrewPosition::powerManagement), getCrewPositionIcon(CrewPosition::powerManagement));
        if (cps.has(CrewPosition::databaseView))
            screen->addStationTab(new DatabaseScreen(container), CrewPosition::databaseView, getCrewPositionName(CrewPosition::databaseView), getCrewPositionIcon(CrewPosition::databaseView));
        if (cps.has(CrewPosition::dockingBay))
            screen->addStationTab(new DockingBayScreen(container), CrewPosition::dockingBay, getCrewPositionName(CrewPosition::dockingBay), getCrewPositionIcon(CrewPosition::dockingBay));
        if (cps.has(CrewPosition::strategicMap))
            screen->addStationTab(new RelayScreen(container, false), CrewPosition::strategicMap, getCrewPositionName(CrewPosition::strategicMap), getCrewPositionIcon(CrewPosition::strategicMap));
        if (cps.has(CrewPosition::commsOnly))
            screen->addStationTab(new CommsScreen(container), CrewPosition::commsOnly, getCrewPositionName(CrewPosition::commsOnly), getCrewPositionIcon(CrewPosition::commsOnly));
        if (cps.has(CrewPosition::shipLog))
            screen->addStationTab(new ShipLogScreen(container), CrewPosition::shipLog, getCrewPositionName(CrewPosition::shipLog), getCrewPositionIcon(CrewPosition::shipLog));
        if (cps.has(CrewPosition::radarOfficer))
            screen->addStationTab(new RadarScreen(container), CrewPosition::radarOfficer, getCrewPositionName(CrewPosition::radarOfficer), getCrewPositionIcon(CrewPosition::radarOfficer));
        if (cps.has(CrewPosition::probeCamera))
            screen->addStationTab(new ProbeScreen(container), CrewPosition::probeCamera, getCrewPositionName(CrewPosition::probeCamera), getCrewPositionIcon(CrewPosition::probeCamera));
        if (cps.has(CrewPosition::targetAnalysis))
            screen->addStationTab(new TargetAnalysisScreen(container), CrewPosition::targetAnalysis, getCrewPositionName(CrewPosition::targetAnalysis), getCrewPositionIcon(CrewPosition::targetAnalysis));
        if (cps.has(CrewPosition::briefing))
            screen->addStationTab(new BriefingScreen(container), CrewPosition::briefing, getCrewPositionName(CrewPosition::briefing), getCrewPositionIcon(CrewPosition::briefing));
        if (cps.has(CrewPosition::droneOperations))
            screen->addStationTab(new DroneOperationsScreen(container), CrewPosition::droneOperations, getCrewPositionName(CrewPosition::droneOperations), getCrewPositionIcon(CrewPosition::droneOperations));
        if (cps.has(CrewPosition::blinkenlights))
            screen->addStationTab(new BlinkenlightsScreen(container), CrewPosition::blinkenlights, getCrewPositionName(CrewPosition::blinkenlights), getCrewPositionIcon(CrewPosition::blinkenlights));

        GuiSelfDestructEntry* sde = new GuiSelfDestructEntry(container, "SELF_DESTRUCT_ENTRY");
        for (int n = 0; n < static_cast<int>(CrewPosition::MAX); n++)
        {
            if (cps.has(static_cast<CrewPosition>(n)))
                sde->enablePosition(CrewPosition(n));
        }

        // Combo screens
        if (cps.has(CrewPosition::tacticalOfficer))
        {
            sde->enablePosition(CrewPosition::weaponsOfficer);
            sde->enablePosition(CrewPosition::helmsOfficer);
        }

        if (cps.has(CrewPosition::engineeringPlus))
            sde->enablePosition(CrewPosition::engineering);

        if (cps.has(CrewPosition::operationsOfficer))
        {
            sde->enablePosition(CrewPosition::scienceOfficer);
            sde->enablePosition(CrewPosition::relayOfficer);
        }

        if (main_screen_control & (1 << monitor_index))
            new GuiMainScreenControls(container);

        screen->finishCreation();
    }
    return result;
}

string getCrewPositionName(CrewPosition position)
{
    switch(position)
    {
    case CrewPosition::helmsOfficer: return tr("crew_screen", "Helms");
    case CrewPosition::weaponsOfficer: return tr("crew_screen", "Weapons");
    case CrewPosition::engineering: return tr("crew_screen", "Engineering");
    case CrewPosition::scienceOfficer: return tr("crew_screen", "Science");
    case CrewPosition::relayOfficer: return tr("crew_screen", "Relay");
    case CrewPosition::tacticalOfficer: return tr("crew_screen", "Tactical");
    case CrewPosition::engineeringPlus: return tr("crew_screen", "Engineering+");
    case CrewPosition::operationsOfficer: return tr("crew_screen", "Operations");
    case CrewPosition::singlePilot: return tr("crew_screen", "Single pilot");
    case CrewPosition::damageControl: return tr("crew_screen", "Damage control");
    case CrewPosition::powerManagement: return tr("crew_screen", "Power management");
    case CrewPosition::databaseView: return tr("crew_screen", "Database");
    case CrewPosition::dockingBay: return tr("crew_screen", "Docking bay");
    case CrewPosition::strategicMap: return tr("crew_screen", "Strategic map");
    case CrewPosition::commsOnly: return tr("crew_screen", "Comms");
    case CrewPosition::beamWeaponsOfficer: return tr("crew_screen", "Beam weapons");
    case CrewPosition::missileWeaponsOfficer: return tr("crew_screen", "Missile weapons");
    case CrewPosition::shipLog: return tr("crew_screen", "Ship's log");
    case CrewPosition::radarOfficer: return tr("crew_screen", "Radar");
    case CrewPosition::probeCamera: return tr("crew_screen", "Probe camera");
    case CrewPosition::targetAnalysis: return tr("crew_screen", "Target analysis");
    case CrewPosition::briefing: return tr("crew_screen", "Briefing");
    case CrewPosition::droneOperations: return tr("crew_screen", "Drone operations");
    case CrewPosition::blinkenlights: return tr("crew_screen", "Blinkenlights");
    default: return "ErrUnk: " + string(static_cast<int>(position));
    }
}

string getCrewPositionIcon(CrewPosition position)
{
    switch (position)
    {
    case CrewPosition::helmsOfficer: return "gui/icons/station-helm";
    case CrewPosition::weaponsOfficer: return "gui/icons/station-weapons";
    case CrewPosition::engineering: return "gui/icons/station-engineering";
    case CrewPosition::scienceOfficer: return "gui/icons/station-science";
    case CrewPosition::relayOfficer: return "gui/icons/station-relay";
    case CrewPosition::beamWeaponsOfficer: return "gui/icons/system_beam";
    case CrewPosition::missileWeaponsOfficer: return "gui/icons/system_missile";
    case CrewPosition::tacticalOfficer: return "gui/icons/station-tactical";
    case CrewPosition::engineeringPlus: return "gui/icons/station-engineering-plus";
    case CrewPosition::operationsOfficer: return "gui/icons/station-operations";
    case CrewPosition::singlePilot: return "gui/icons/station-single-pilot";
    case CrewPosition::damageControl: return "gui/icons/system_health";
    case CrewPosition::powerManagement: return "gui/icons/energy";
    case CrewPosition::databaseView: return "gui/icons/station-database";
    case CrewPosition::dockingBay: return "gui/icons/docking";
    case CrewPosition::strategicMap: return "gui/icons/station-strategic-map";
    case CrewPosition::commsOnly: return "gui/icons/station-comms";
    case CrewPosition::shipLog: return "gui/icons/station-ship-log";
    case CrewPosition::radarOfficer: return "gui/icons/station-radar";
    case CrewPosition::probeCamera: return "gui/icons/scan-probe";
    case CrewPosition::targetAnalysis: return "gui/icons/lock";
    case CrewPosition::briefing: return "gui/icons/station-briefing";
    case CrewPosition::droneOperations: return "gui/icons/station-drone-operations";
    case CrewPosition::blinkenlights: return "gui/icons/station-engineering";
    default: return "ErrUnk: " + string(static_cast<int>(position));
    }
}

bool PlayerInfo::hasPlayerAtPosition(sp::ecs::Entity entity, CrewPosition position)
{
    foreach (PlayerInfo, i, player_info_list)
        if (i->ship == entity && i->hasPosition(position)) return true;

    return false;
}
