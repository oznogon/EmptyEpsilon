#pragma once

#include "script/environment.h"

#include "components/ai.h"
#include "components/collision.h"
#include "components/comms.h"
#include "components/customshipfunction.h"
#include "components/docking.h"
#include "components/faction.h"
#include "components/hull.h"
#include "components/missiletubes.h"
#include "components/missileWeaponData.h"
#include "components/mounts.h"
#include "components/player.h"
#include "components/rendering.h"
#include "components/scanning.h"

namespace sp::script
{
template<> struct Convert<SingularityRenderer::Type>
{
    static int toLua(lua_State* L, SingularityRenderer::Type value) {
        switch(value)
        {
        case SingularityRenderer::Type::BlackHole: lua_pushstring(L, "blackhole"); break;
        case SingularityRenderer::Type::WormHole: lua_pushstring(L, "wormhole"); break;
        }
        return 1;
    }
    static SingularityRenderer::Type fromLua(lua_State* L, int idx)
    {
        string str = string(luaL_checkstring(L, idx)).lower();

        if (str == "blackhole" || str == "black_hole" || str == "black hole")
            return SingularityRenderer::Type::BlackHole;

        if (str == "wormhole" || str == "worm_hole" || str == "worm hole")
            return SingularityRenderer::Type::WormHole;

        luaL_error(L, "Unknown singularity type: %s", str.c_str());

        return SingularityRenderer::Type::BlackHole;
    }
};
template<> struct Convert<DamageType> {
    static int toLua(lua_State* L, DamageType value) {
        switch(value) {
        case DamageType::Energy: lua_pushstring(L, "energy"); break;
        case DamageType::Kinetic: lua_pushstring(L, "kinetic"); break;
        case DamageType::EMP: lua_pushstring(L, "emp"); break;
        }
        return 1;
    }
    static DamageType fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "energy")
            return DamageType::Energy;
        else if (str == "kinetic")
            return DamageType::Kinetic;
        else if (str == "emp")
            return DamageType::EMP;
        luaL_error(L, "Unknown damage type: %s", str.c_str());
        return DamageType::Energy;
    }
};
template<> struct Convert<sp::Physics::Type> {
    static int toLua(lua_State* L, sp::Physics::Type value) {
        switch(value) {
        case sp::Physics::Type::Sensor: lua_pushstring(L, "sensor"); break;
        case sp::Physics::Type::Dynamic: lua_pushstring(L, "dynamic"); break;
        case sp::Physics::Type::Static: lua_pushstring(L, "static"); break;
        }
        return 1;
    }
    static sp::Physics::Type fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "sensor")
            return sp::Physics::Type::Sensor;
        else if (str == "dynamic")
            return sp::Physics::Type::Dynamic;
        else if (str == "static")
            return sp::Physics::Type::Static;
        luaL_error(L, "Unknown physics type: %s", str.c_str());
        return sp::Physics::Type::Sensor;
    }
};
template<> struct Convert<FactionRelation> {
    static int toLua(lua_State* L, FactionRelation value) {
        switch(value) {
        case FactionRelation::Friendly: lua_pushstring(L, "friendly"); break;
        case FactionRelation::Neutral: lua_pushstring(L, "neutral"); break;
        case FactionRelation::Enemy: lua_pushstring(L, "enemy"); break;
        }
        return 1;
    }
    static FactionRelation fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "friendly")
            return FactionRelation::Friendly;
        else if (str == "neutral")
            return FactionRelation::Neutral;
        else if (str == "enemy")
            return FactionRelation::Enemy;
        luaL_error(L, "Unknown relation type: %s", str.c_str());
        return FactionRelation::Neutral;
    }
};
template<> struct Convert<ScanState::State> {
    static int toLua(lua_State* L, ScanState::State value) {
        switch(value) {
        case ScanState::State::NotScanned: lua_pushstring(L, "none"); break;
        case ScanState::State::FriendOrFoeIdentified: lua_pushstring(L, "fof"); break;
        case ScanState::State::SimpleScan: lua_pushstring(L, "simple"); break;
        case ScanState::State::FullScan: lua_pushstring(L, "full"); break;
        }
        return 1;
    }
    static ScanState::State fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "none" || str == "notscanned" || str == "not")
            return ScanState::State::NotScanned;
        else if (str == "fof" || str == "friendorfoeidentified")
            return ScanState::State::FriendOrFoeIdentified;
        else if (str == "simple" || str == "simplescan")
            return ScanState::State::SimpleScan;
        else if (str == "full" || str == "fullscan")
            return ScanState::State::FullScan;
        luaL_error(L, "Unknown scan state type: %s", str.c_str());
        return ScanState::State::NotScanned;
    }
};
template<> struct Convert<AIOrder> {
    static int toLua(lua_State* L, AIOrder value) {
        switch(value) {
        case AIOrder::Idle: lua_pushstring(L, "Idle"); break;
        case AIOrder::Roaming: lua_pushstring(L, "Roaming"); break;
        case AIOrder::Retreat: lua_pushstring(L, "Retreat"); break;
        case AIOrder::StandGround: lua_pushstring(L, "Stand Ground"); break;
        case AIOrder::DefendLocation: lua_pushstring(L, "Defend Location"); break;
        case AIOrder::DefendTarget: lua_pushstring(L, "Defend Target"); break;
        case AIOrder::FlyFormation: lua_pushstring(L, "Fly in formation"); break;
        case AIOrder::FlyTowards: lua_pushstring(L, "Fly towards"); break;
        case AIOrder::FlyTowardsBlind: lua_pushstring(L, "Fly towards (ignore all)"); break;
        case AIOrder::Dock: lua_pushstring(L, "Dock"); break;
        case AIOrder::Attack: lua_pushstring(L, "Attack"); break;
        }
        return 1;
    }
    static AIOrder fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "idle")
            return AIOrder::Idle;
        else if (str == "roaming")
            return AIOrder::Roaming;
        else if (str == "retreat")
            return AIOrder::Retreat;
        else if (str == "standground" || str == "stand ground")
            return AIOrder::StandGround;
        else if (str == "defendlocation" || str == "defend location")
            return AIOrder::DefendLocation;
        else if (str == "defendtarget" || str == "defend target")
            return AIOrder::DefendTarget;
        else if (str == "flyformation" || str == "fly in formation")
            return AIOrder::FlyFormation;
        else if (str == "flytowards" || str == "fly towards")
            return AIOrder::FlyTowards;
        else if (str == "flytowardsblind" || str == "fly towards (ignore all)")
            return AIOrder::FlyTowardsBlind;
        else if (str == "dock")
            return AIOrder::Dock;
        else if (str == "attack")
            return AIOrder::Attack;
        luaL_error(L, "Unknown AIOrder type: %s", str.c_str());
        return AIOrder::Idle;
    }
};
template<> struct Convert<EMissileSizes> {
    static int toLua(lua_State* L, EMissileSizes value) {
        switch(value) {
        case MS_Small: lua_pushstring(L, "small"); break;
        case MS_Medium: lua_pushstring(L, "medium"); break;
        case MS_Large: lua_pushstring(L, "large"); break;
        default: lua_pushstring(L, "medium"); break;
        }
        return 1;
    }
    static EMissileSizes fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "small")
            return MS_Small;
        else if (str == "medium")
            return MS_Medium;
        else if (str == "large")
            return MS_Large;
        return MS_Medium;
    }
};
template<> struct Convert<ShipSystem::Type> {
    static int toLua(lua_State* L, ShipSystem::Type value) {
        switch(value) {
        case ShipSystem::Type::Reactor: lua_pushstring(L, "reactor"); break;
        case ShipSystem::Type::BeamWeapons: lua_pushstring(L, "beamweapons"); break;
        case ShipSystem::Type::MissileSystem: lua_pushstring(L, "missilesystem"); break;
        case ShipSystem::Type::Maneuver: lua_pushstring(L, "maneuver"); break;
        case ShipSystem::Type::Impulse: lua_pushstring(L, "impulse"); break;
        case ShipSystem::Type::Warp: lua_pushstring(L, "warp"); break;
        case ShipSystem::Type::JumpDrive: lua_pushstring(L, "jumpdrive"); break;
        case ShipSystem::Type::FrontShield: lua_pushstring(L, "frontshield"); break;
        case ShipSystem::Type::RearShield: lua_pushstring(L, "rearshield"); break;
        case ShipSystem::Type::UtilityBeam: lua_pushstring(L, "utilitybeam"); break;
        case ShipSystem::Type::DockingBay: lua_pushstring(L, "dockingbay"); break;
        case ShipSystem::Type::Sensors: lua_pushstring(L, "sensors"); break;
        default: lua_pushstring(L, "none"); break;
        }
        return 1;
    }
    static ShipSystem::Type fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "none")
            return ShipSystem::Type::None;
        else if (str == "reactor")
            return ShipSystem::Type::Reactor;
        else if (str == "beamweapons")
            return ShipSystem::Type::BeamWeapons;
        else if (str == "missilesystem")
            return ShipSystem::Type::MissileSystem;
        else if (str == "maneuver")
            return ShipSystem::Type::Maneuver;
        else if (str == "impulse")
            return ShipSystem::Type::Impulse;
        else if (str == "warp")
            return ShipSystem::Type::Warp;
        else if (str == "jumpdrive")
            return ShipSystem::Type::JumpDrive;
        else if (str == "frontshield")
            return ShipSystem::Type::FrontShield;
        else if (str == "rearshield")
            return ShipSystem::Type::RearShield;
        else if (str == "utilitybeam")
            return ShipSystem::Type::UtilityBeam;
        else if (str == "dockingbay")
            return ShipSystem::Type::DockingBay;
        else if (str == "sensors")
            return ShipSystem::Type::Sensors;
        luaL_error(L, "Unknown ShipSystem::Type: %s", str.c_str());
        return ShipSystem::Type::None;
    }
};

template<> struct Convert<DockingPort::State> {
    static int toLua(lua_State* L, DockingPort::State value) {
        switch(value) {
        case DockingPort::State::NotDocking: lua_pushstring(L, "not_docking"); break;
        case DockingPort::State::Docking: lua_pushstring(L, "docking"); break;
        case DockingPort::State::Docked: lua_pushstring(L, "docked"); break;
        default: lua_pushstring(L, "none"); break;
        }
        return 1;
    }
    static DockingPort::State fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "not_docking")
            return DockingPort::State::NotDocking;
        else if (str == "docking")
            return DockingPort::State::Docking;
        else if (str == "docked")
            return DockingPort::State::Docked;
        luaL_error(L, "Unknown DockingPort::State: %s", str.c_str());
        return DockingPort::State::NotDocking;
    }
};
template<> struct Convert<DockingBay::Berth::Type> {
    static int toLua(lua_State* L, DockingBay::Berth::Type value) {
        switch(value)
        {
        case DockingBay::Berth::Type::Hangar: lua_pushstring(L, "hangar"); break;
        case DockingBay::Berth::Type::Energy: lua_pushstring(L, "energy"); break;
        case DockingBay::Berth::Type::Supply: lua_pushstring(L, "missiles"); break;
        case DockingBay::Berth::Type::Thermal: lua_pushstring(L, "thermal"); break;
        case DockingBay::Berth::Type::Repair: lua_pushstring(L, "repair"); break;
        case DockingBay::Berth::Type::Storage: lua_pushstring(L, "storage"); break;
        }

        return 1;
    }
    static DockingBay::Berth::Type fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "hangar")
            return DockingBay::Berth::Type::Hangar;
        else if (str == "energy")
            return DockingBay::Berth::Type::Energy;
        else if (str == "missiles")
            return DockingBay::Berth::Type::Supply;
        else if (str == "thermal")
            return DockingBay::Berth::Type::Thermal;
        else if (str == "repair")
            return DockingBay::Berth::Type::Repair;
        else if (str == "storage")
            return DockingBay::Berth::Type::Storage;
        luaL_error(L, "Unknown DockingBay::Berth::Type: %s", str.c_str());
        return DockingBay::Berth::Type::Storage;
    }
};
template<> struct Convert<CommsTransmitter::State> {
    static int toLua(lua_State* L, CommsTransmitter::State value) {
        switch(value) {
        case CommsTransmitter::State::Inactive: lua_pushstring(L, "inactive"); break;
        case CommsTransmitter::State::OpeningChannel: lua_pushstring(L, "opening"); break;
        case CommsTransmitter::State::BeingHailed: lua_pushstring(L, "hailed"); break;
        case CommsTransmitter::State::BeingHailedByGM: lua_pushstring(L, "hailed_gm"); break;
        case CommsTransmitter::State::ChannelOpen: lua_pushstring(L, "open"); break;
        case CommsTransmitter::State::ChannelOpenPlayer: lua_pushstring(L, "open_player"); break;
        case CommsTransmitter::State::ChannelOpenGM: lua_pushstring(L, "open_gm"); break;
        case CommsTransmitter::State::ChannelFailed: lua_pushstring(L, "failed"); break;
        case CommsTransmitter::State::ChannelBroken: lua_pushstring(L, "broken"); break;
        case CommsTransmitter::State::ChannelClosed: lua_pushstring(L, "closed"); break;
        default: lua_pushstring(L, "none"); break;
        }
        return 1;
    }
    static CommsTransmitter::State fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "inactive")
            return CommsTransmitter::State::Inactive;
        else if (str == "opening")
            return CommsTransmitter::State::OpeningChannel;
        else if (str == "hailed")
            return CommsTransmitter::State::BeingHailed;
        else if (str == "hailed_gm")
            return CommsTransmitter::State::BeingHailedByGM;
        else if (str == "open")
            return CommsTransmitter::State::ChannelOpen;
        else if (str == "open_player")
            return CommsTransmitter::State::ChannelOpenPlayer;
        else if (str == "open_gm")
            return CommsTransmitter::State::ChannelOpenGM;
        else if (str == "failed")
            return CommsTransmitter::State::ChannelFailed;
        else if (str == "broken")
            return CommsTransmitter::State::ChannelBroken;
        else if (str == "closed")
            return CommsTransmitter::State::ChannelClosed;
        luaL_error(L, "Unknown CommsTransmitter::State: %s", str.c_str());
        return CommsTransmitter::State::Inactive;
    }
};
template<> struct Convert<AlertLevel> {
    static int toLua(lua_State* L, AlertLevel value) {
        switch(value) {
        case AlertLevel::Normal:      lua_pushstring(L, "Normal"); break;
        case AlertLevel::YellowAlert: lua_pushstring(L, "Yellow alert"); break;
        case AlertLevel::RedAlert:    lua_pushstring(L, "Red alert"); break;
        default: lua_pushstring(L, "none"); break;
        }
        return 1;
    }
    static AlertLevel fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "normal")
            return AlertLevel::Normal;
        else if (str == "yellow alert" || str == "yellow")
            return AlertLevel::YellowAlert;
        else if (str == "red alert" || str == "red")
            return AlertLevel::RedAlert;
        luaL_error(L, "Unknown AlertLevel: %s", str.c_str());
        return AlertLevel::Normal;
    }
};
template<> struct Convert<CustomShipFunctions::Function::Type> {
    static int toLua(lua_State* L, CustomShipFunctions::Function::Type value) {
        switch(value) {
        case CustomShipFunctions::Function::Type::Info: lua_pushstring(L, "info"); break;
        case CustomShipFunctions::Function::Type::Button: lua_pushstring(L, "button"); break;
        case CustomShipFunctions::Function::Type::Message: lua_pushstring(L, "message"); break;
        default: lua_pushstring(L, "none"); break;
        }
        return 1;
    }
    static CustomShipFunctions::Function::Type fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "info")
            return CustomShipFunctions::Function::Type::Info;
        else if (str == "button")
            return CustomShipFunctions::Function::Type::Button;
        else if (str == "message")
            return CustomShipFunctions::Function::Type::Message;
        luaL_error(L, "Unknown CustomShipFunctions::Function::Type: %s", str.c_str());
        return CustomShipFunctions::Function::Type::Info;
    }
};

template<> struct Convert<MainScreenSetting> {
    static int toLua(lua_State* L, MainScreenSetting value) {
        switch(value) {
        case MainScreenSetting::Front: lua_pushstring(L, "front"); break;
        case MainScreenSetting::Back: lua_pushstring(L, "back"); break;
        case MainScreenSetting::Left: lua_pushstring(L, "left"); break;
        case MainScreenSetting::Right: lua_pushstring(L, "right"); break;
        case MainScreenSetting::Target: lua_pushstring(L, "target"); break;
        case MainScreenSetting::Tactical: lua_pushstring(L, "tactical"); break;
        case MainScreenSetting::LongRange: lua_pushstring(L, "longrange"); break;
        case MainScreenSetting::Strategic: lua_pushstring(L, "strategic"); break;
        case MainScreenSetting::Camera: lua_pushstring(L, "camera"); break;
        default: lua_pushstring(L, "none"); break;
        }
        return 1;
    }
    static MainScreenSetting fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "front")
            return MainScreenSetting::Front;
        else if (str == "back")
            return MainScreenSetting::Back;
        else if (str == "left")
            return MainScreenSetting::Left;
        else if (str == "right")
            return MainScreenSetting::Right;
        else if (str == "target")
            return MainScreenSetting::Target;
        else if (str == "tactical")
            return MainScreenSetting::Tactical;
        else if (str == "longrange")
            return MainScreenSetting::LongRange;
        else if (str == "strategic")
            return MainScreenSetting::Strategic;
        else if (str == "camera")
            return MainScreenSetting::Camera;
        luaL_error(L, "Unknown MainScreenSetting: %s", str.c_str());
        return MainScreenSetting::Front;
    }
};
template<> struct Convert<MainScreenOverlay> {
    static int toLua(lua_State* L, MainScreenOverlay value) {
        switch(value) {
        case MainScreenOverlay::HideComms: lua_pushstring(L, "hidecomms"); break;
        case MainScreenOverlay::ShowComms: lua_pushstring(L, "showcomms"); break;
        default: lua_pushstring(L, "none"); break;
        }
        return 1;
    }
    static MainScreenOverlay fromLua(lua_State* L, int idx) {
        string str = string(luaL_checkstring(L, idx)).lower();
        if (str == "hidecomms")
            return MainScreenOverlay::HideComms;
        else if (str == "showcomms")
            return MainScreenOverlay::ShowComms;
        luaL_error(L, "Unknown MainScreenOverlay: %s", str.c_str());
        return MainScreenOverlay::HideComms;
    }
};

template<> struct Convert<MountType>
{
    static int toLua(lua_State* L, MountType value)
    {
        switch (value)
        {
        case MountType::BeamWeapon:
            lua_pushstring(L, "beam");
            break;
        case MountType::MissileWeapon:
            lua_pushstring(L, "missile");
            break;
        case MountType::UtilityBeam:
            lua_pushstring(L, "utility");
            break;
        default:
            lua_pushstring(L, "beam");
            break;
        }

        return 1;
    }
    static MountType fromLua(lua_State* L, int idx)
    {
        if (lua_type(L, idx) == LUA_TNUMBER)
        {
            int v = static_cast<int>(lua_tonumber(L, idx));
            if (v >= 0 && v <= 2) return static_cast<MountType>(v);
        }

        string str = string(luaL_checkstring(L, idx)).lower();

        if (str == "beam") return MountType::BeamWeapon;
        else if (str == "missile") return MountType::MissileWeapon;
        else if (str == "utility") return MountType::UtilityBeam;

        luaL_error(L, "[enum] Unknown MountType: %s", str.c_str());
        return MountType::BeamWeapon;
    }
};

template<> struct Convert<MountState>
{
    static int toLua(lua_State* L, MountState value)
    {
        switch (value)
        {
        case MountState::Empty:
            lua_pushstring(L, "empty");
            break;
        case MountState::Loading:
            lua_pushstring(L, "loading");
            break;
        case MountState::Loaded:
            lua_pushstring(L, "loaded");
            break;
        case MountState::Unloading:
            lua_pushstring(L, "unloading");
            break;
        case MountState::Firing:
            lua_pushstring(L, "firing");
            break;
        }

        return 1;
    }

    static MountState fromLua(lua_State* L, int idx)
    {
        if (lua_type(L, idx) == LUA_TNUMBER)
        {
            int v = static_cast<int>(lua_tonumber(L, idx));
            if (v >= 0 && v <= 4) return static_cast<MountState>(v);
        }

        string str = string(luaL_checkstring(L, idx)).lower();

        if (str == "empty") return MountState::Empty;
        else if (str == "loading") return MountState::Loading;
        else if (str == "loaded") return MountState::Loaded;
        else if (str == "unloading") return MountState::Unloading;
        else if (str == "firing") return MountState::Firing;

        luaL_error(L, "[enum] Unknown MountState type: %s", str.c_str());

        return MountState::Empty;
    }
};

}
