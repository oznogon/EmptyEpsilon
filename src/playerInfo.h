#pragma once

#include "multiplayer.h"
#include "components/missileWeaponData.h"
#include "crewPosition.h"

#include "components/player.h"

#include "systems/shipsystemssystem.h"
#include "systems/utilityBeam.h"

enum class AIOrder;

class PlayerInfo;
class RenderLayer;
class GuiCanvas;
extern P<PlayerInfo> my_player_info;
extern sp::ecs::Entity my_spaceship;
extern PVector<PlayerInfo> player_info_list;

class PlayerInfo : public MultiplayerObject
{
public:
    int32_t client_id = -1;

    std::vector<CrewPositions> crew_positions;
    uint32_t main_screen = 0;
    uint32_t main_screen_control = 0;
    sp::ecs::Entity ship;
    string name;
    string last_ship_password = "";
    // Server acknowledgement of this client's latest target requests.
    uint32_t scan_target_ack_sequence = 0;
    uint32_t scan_target_ack_revision = 0;
    uint32_t target_ack_sequence = 0;
    uint32_t target_ack_revision = 0;
    uint32_t beam_target_ack_sequence = 0;
    uint32_t beam_target_ack_revision = 0;
    uint32_t missile_target_ack_sequence = 0;
    uint32_t missile_target_ack_revision = 0;

    PlayerInfo();

    void reset();

    int countTotalPlayerPositions();
    int countPlayerPositionsOnMonitor(int monitor);
    bool hasPosition(CrewPosition cp);
    bool isOnlyMainScreen(int monitor_index);

    void commandTargetRotation(float target);
    void commandTurnSpeed(float turnSpeed);
    void commandImpulse(float target);
    void commandWarp(int target);
    void commandJump(float distance);
    void commandAbortJump();
    void commandSetTarget(sp::ecs::Entity target, uint32_t request_sequence = 0);
    void commandSetAnalysisTarget(sp::ecs::Entity target);
    void commandSetBeamTarget(sp::ecs::Entity target, uint32_t request_sequence = 0);
    void commandSetMissileTarget(sp::ecs::Entity target, uint32_t request_sequence = 0);
    void commandSetCommsTarget(sp::ecs::Entity target);
    void commandSetHackingTarget(sp::ecs::Entity target);
    void commandSetScanTarget(sp::ecs::Entity target, uint32_t request_sequence = 0);
    void commandSetUtilityBeamTarget(sp::ecs::Entity target);
    void commandSetScienceLink(sp::ecs::Entity probe);
    void commandClearScienceLink();
    void commandProbeTargetRotation(float target);
    void commandLoadTube(uint32_t tube_number, int missileType);
    void commandUnloadTube(uint32_t tube_number);
    void commandFireTube(uint32_t tube_number, float missile_target_angle);
    void commandFireTubeAtTarget(uint32_t tube_number, sp::ecs::Entity target);
    void commandTransferMissile(sp::ecs::Entity target, int missile_type, int quantity);
    void commandSetShields(bool enabled);
    void commandMainScreenSetting(MainScreenSetting mainScreen);
    void commandMainScreenFirstPerson(bool enabled);
    void commandMainScreenOverlay(MainScreenOverlay mainScreen);
    void commandScan(sp::ecs::Entity object, sp::ecs::Entity link_source = sp::ecs::Entity());
    void commandSetSystemPowerRequest(ShipSystem::Type system, float power_level);
    void commandSetSystemCoolantRequest(ShipSystem::Type system, float coolant_level);
    void commandDock(sp::ecs::Entity station);
    void commandUndock();
    void commandLaunchInternal(sp::ecs::Entity entity);
    void commandMoveInternalToBerth(sp::ecs::Entity entity, int berth_index);
    void commandCancelInternalMove(sp::ecs::Entity entity);
    void commandSetBerthTransferDirection(int berth_index, int direction);
    void commandGenerateSupplyDrop(int berth_index);
    void commandAbortDock();
    void commandOpenTextComm(sp::ecs::Entity obj);
    void commandCloseTextComm();
    void commandAnswerCommHail(bool awnser);
    void commandSendComm(uint8_t index);
    void commandSendCommPlayer(string message);
    void commandSetAutoRepair(bool enabled);
    void commandSetBeamFrequency(int32_t frequency);
    void commandSetBeamSystemTarget(ShipSystem::Type system);
    void commandSetBeamFiringEnabled(bool enabled);
    void commandSetShieldFrequency(int32_t frequency);
    void commandAddWaypoint(glm::vec2 position, int32_t set_id = 1);
    void commandRemoveWaypoint(int32_t index, int32_t set_id = 1);
    void commandMoveWaypoint(int32_t index, glm::vec2 position, int32_t set_id = 1);
    void commandSetWaypointRoute(bool is_route, int32_t set_id);
    void commandActivateSelfDestruct();
    void commandCancelSelfDestruct();
    void commandConfirmDestructCode(int8_t index, uint32_t code);
    void commandCombatManeuverBoost(float amount);
    void commandCombatManeuverStrafe(float strafe);
    void commandLaunchProbe(glm::vec2 target_position);
    void commandTransferProbe(sp::ecs::Entity target, int quantity);
    void commandScanDone();
    void commandScanCancel();
    void commandSetAlertLevel(AlertLevel level);
    void commandHackingFinished(sp::ecs::Entity target, ShipSystem::Type target_system);
    void commandCustomFunction(string name);

    void commandSetDroneLink(sp::ecs::Entity drone);
    void commandDroneTargetRotation(float target);
    void commandDroneImpulse(float target);
    void commandDroneWarp(int target);
    void commandDroneJump(float distance);
    void commandDroneAbortJump();
    void commandDroneSetTarget(sp::ecs::Entity target);
    void commandDroneSetShields(bool enabled);
    void commandDroneLoadTube(uint32_t tube_number, int type);
    void commandDroneUnloadTube(uint32_t tube_number);
    void commandDroneFireTube(uint32_t tube_number, float missile_target_angle);
    void commandDroneCombatManeuverBoost(float amount);
    void commandDroneCombatManeuverStrafe(float strafe);
    void commandDroneSetBeamFrequency(int32_t frequency);
    void commandDroneSetBeamSystemTarget(ShipSystem::Type system);
    void commandDroneDock(sp::ecs::Entity station);
    void commandDroneUndock();
    void commandDroneAbortDock();
    void commandSetAIOrder(sp::ecs::Entity entity, AIOrder order, sp::ecs::Entity order_target = sp::ecs::Entity());

    void commandSetCrewPosition(int monitor_index, CrewPosition position, bool active);
    void commandSetShip(sp::ecs::Entity entity);
    void commandSetMainScreen(int monitor_index, bool enabled);
    void commandSetMainScreenControl(int monitor_index, bool control);
    void commandSetName(const string& name);

    void commandCrewSetTargetPosition(sp::ecs::Entity crew, glm::ivec2 target);

    void commandSetUtilityBeam(bool enabled);
    void commandSetCustomUtilityBeamMode(string name);
    void commandSetUtilityBeamDirection(float direction);
    void commandSetUtilityBeamArc(float arc);
    void commandSetUtilityBeamRange(float range);
    void commandSetUtilityBeamTurretLock(bool locked);

    virtual void onReceiveClientCommand(int32_t client_id, sp::io::DataBuffer& packet) override;

    GuiCanvas* spawnUI(int monitor_index, RenderLayer* render_layer);

    static bool hasPlayerAtPosition(sp::ecs::Entity entity, CrewPosition position);
};

string getCrewPositionName(CrewPosition position);
string getCrewPositionIcon(CrewPosition position);
