#include "ecs.h"
#include "script/components.h"
#include "ecs/multiplayer.h"
#include <engine.h>

#include "multiplayer/analysisTarget.h"
#include "multiplayer/beamweapon.h"
#include "multiplayer/beamWeaponTarget.h"
#include "multiplayer/briefing.h"
#include "multiplayer/cinematicCamera.h"
#include "multiplayer/collision.h"
#include "multiplayer/comms.h"
#include "multiplayer/constantParticleEmitter.h"
#include "multiplayer/coolant.h"
#include "multiplayer/customshipfunction.h"
#include "multiplayer/database.h"
#include "multiplayer/docking.h"
#include "multiplayer/dockingbaysystem.h"
#include "multiplayer/drone.h"
#include "multiplayer/faction.h"
#include "multiplayer/gravity.h"
#include "multiplayer/hacking.h"
#include "multiplayer/hackTarget.h"
#include "multiplayer/hull.h"
#include "multiplayer/impulse.h"
#include "multiplayer/internalrooms.h"
#include "multiplayer/jumpdrive.h"
#include "multiplayer/maneuveringthrusters.h"
#include "multiplayer/missile.h"
#include "multiplayer/missiletubes.h"
#include "multiplayer/missileWeaponDataRep.h"
#include "multiplayer/missileWeaponTarget.h"
#include "multiplayer/mounts.h"
#include "multiplayer/moveto.h"
#include "multiplayer/name.h"
#include "multiplayer/orbit.h"
#include "multiplayer/player.h"
#include "multiplayer/probe.h"
#include "multiplayer/radar.h"
#include "multiplayer/radarblock.h"
#include "multiplayer/reactor.h"
#include "multiplayer/rendering.h"
#include "multiplayer/scanning.h"
#include "multiplayer/selfdestruct.h"
#include "multiplayer/sensors.h"
#include "multiplayer/sfx.h"
#include "multiplayer/shields.h"
#include "multiplayer/shiplog.h"
#include "multiplayer/spin.h"
#include "multiplayer/target.h"
#include "multiplayer/teleporter.h"
#include "multiplayer/utilityBeam.h"
#include "multiplayer/warp.h"
#include "multiplayer/zone.h"

#include "systems/ai.h"
#include "systems/basicmovement.h"
#include "systems/beamweapon.h"
#include "systems/cinematicCamera.h"
#include "systems/collisionDamage.h"
#include "systems/comms.h"
#include "systems/constantParticleEmitter.h"
#include "systems/coolantsystem.h"
#include "systems/debugrender.h"
#include "systems/destroy.h"
#include "systems/docking.h"
#include "systems/dronecontrolsystem.h"
#include "systems/dynamicradarsystem.h"
#include "systems/engineThruster.h"
#include "systems/energysystem.h"
#include "systems/gm.h"
#include "systems/gravity.h"
#include "systems/impulse.h"
#include "systems/interpolation.h"
#include "systems/internalcrew.h"
#include "systems/jumpsystem.h"
#include "systems/lifetimesystem.h"
#include "systems/maneuvering.h"
#include "systems/missilesystem.h"
#include "systems/pathfinding.h"
#include "systems/pickup.h"
#include "systems/planet.h"
#include "systems/radar.h"
#include "systems/radarblock.h"
#include "systems/rendering.h"
#include "systems/scanning.h"
#include "systems/selfdestruct.h"
#include "systems/sfx.h"
#include "systems/shieldsystem.h"
#include "systems/shipsystemssystem.h"
#include "systems/teleporter.h"
#include "systems/utilityBeam.h"
#include "systems/warpsystem.h"
#include "systems/zone.h"

void initSystemsAndComponents()
{
    sp::ecs::MultiplayerReplication::registerComponentReplication<BeamWeaponSysReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<BeamEffectReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<UtilityBeamReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<UtilityBeamEffectReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<CommsReceiverReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<CommsTransmitterReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<CoolantReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<CustomShipFunctionsReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<DatabaseReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<DockingBayReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<DockingBaySystemReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<DockingPortReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<FactionReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<FactionInfoReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<GravityReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<HackingDeviceReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<HackingTargetReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<HullReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ImpulseEngineReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<InternalRoomsReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<InternalCrewReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<JumpDriveReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ManeuveringThrustersReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<CombatManeuveringThrustersReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<MissileFlightReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<MissileHomingReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ConstantParticleEmitterReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<MissileTubesReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<MissileWeaponDataReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<MoveToReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<CallSignReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<TypeNameReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<OrbitReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<PlayerControlReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<WaypointsReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ScanProbeLauncherReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<RadarTraceReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<RawRadarSignatureInfoReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<DynamicRadarSignatureInfoReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<LongRangeRadarReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<RadarLinkReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ShareShortRangeRadarReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<AllowRadarLinkReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<RadarBlockReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<NeverRadarBlockedReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ReactorReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<MeshRenderComponentReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<DecalComponentReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<EngineEmitterReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<NebulaRendererReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ExplosionEffectReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<PlanetRenderReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<BillboardRendererReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<SingularityRendererReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ScanStateReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ScienceDescriptionReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ScienceScannerReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<SelfDestructReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<SfxReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ShieldsReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ShipLogReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<BriefingReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<SpinReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<TargetReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<TeleporterReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<BeamWeaponTargetReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<MissileWeaponTargetReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<HackTargetReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<AnalysisTargetReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<WarpDriveReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<WarpJammerReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<ZoneReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<AllowDroneLinkReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<DroneControllerReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<DroneLinkReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<SensorsSystemReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<sp::multiplayer::TransformReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<sp::multiplayer::PhysicsReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<CinematicCameraReplication>();
    sp::ecs::MultiplayerReplication::registerComponentReplication<MountsReplication>();

    sp::ecs::Entity::setPreDestroyCallback(OnDestroySystem::destroyCallback);

    engine->registerSystem<AISystem>();
    engine->registerSystem<DamageSystem>();
    engine->registerSystem<EnergySystem>();
    engine->registerSystem<DockingSystem>();
    engine->registerSystem<CommsSystem>();
    engine->registerSystem<JumpSystem>(); // must be before impulse/warp
    engine->registerSystem<ImpulseSystem>();
    engine->registerSystem<ManeuveringSystem>();
    engine->registerSystem<WarpSystem>();
    engine->registerSystem<BeamWeaponSystem>();
    engine->registerSystem<UtilityBeamSystem>();
    engine->registerSystem<LifeTimeSystem>();
    engine->registerSystem<ConstantParticleEmitterSystem>();
    engine->registerSystem<MissileSystem>();
    engine->registerSystem<ShieldSystem>();
    engine->registerSystem<CoolantSystem>();
    engine->registerSystem<ShipSystemsSystem>();
    engine->registerSystem<DynamicRadarSystem>();
    engine->registerSystem<SelfDestructSystem>();
    engine->registerSystem<SfxSystem>();
    engine->registerSystem<BasicMovementSystem>();
    engine->registerSystem<InterpolationSystem>(); // must be after BasicMovementSystem
    engine->registerSystem<GravitySystem>();
    engine->registerSystem<TeleporterSystem>();
    engine->registerSystem<InternalCrewSystem>();
#ifndef EE_WASM_HEADLESS
    // PathFindingSystem owns a worker thread. A client-only wasm build has no
    // pthreads and receives authoritative positions from the server, so it
    // does not need local pathfinding.
    engine->registerSystem<PathFindingSystem>();
#endif
    engine->registerSystem<NebulaRenderSystem>();
    engine->registerSystem<ExplosionRenderSystem>();
    engine->registerSystem<BillboardRenderSystem>();
    engine->registerSystem<PlanetRenderSystem>();
    engine->registerSystem<PlanetTransparentRenderSystem>();
    engine->registerSystem<MeshRenderSystem>();
    engine->registerSystem<EngineThrusterRenderSystem>();
    engine->registerSystem<ScanningSystem>();
    engine->registerSystem<NebulaRadarRendering>();
    engine->registerSystem<BasicRadarRendering>();
    engine->registerSystem<RadarBlockSystem>();
    engine->registerSystem<ZoneSystem>();
    engine->registerSystem<GMRadarRender>();
    engine->registerSystem<CinematicCameraSystem>();
    engine->registerSystem<PickupSystem>();
    engine->registerSystem<CollisionDamageSystem>();
    engine->registerSystem<DroneControlSystem>();
#ifdef DEBUG
    engine->registerSystem<DebugRenderSystem>();
#endif
    initComponentScriptBindings();
}
