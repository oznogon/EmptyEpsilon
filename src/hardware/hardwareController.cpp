#include "hardwareController.h"
#include "serialDriver.h"
#include "logging.h"
#include "gameGlobalInfo.h"
#include "playerInfo.h"
#include "preferenceManager.h"
#include "ecs/query.h"

#include "components/analysisTarget.h"
#include "components/beamweapon.h"
#include "components/collision.h"
#include "components/comms.h"
#include "components/coolant.h"
#include "components/docking.h"
#include "components/drone.h"
#include "components/hull.h"
#include "components/impulse.h"
#include "components/jumpdrive.h"
#include "components/maneuveringthrusters.h"
#include "components/missiletubes.h"
#include "components/mounts.h"
#include "components/player.h"
#include "components/probe.h"
#include "components/reactor.h"
#include "components/scanning.h"
#include "components/selfdestruct.h"
#include "components/shields.h"
#include "components/utilityBeam.h"
#include "components/warpdrive.h"

#include "vectorUtils.h"
#include "systems/comms.h"
#include "systems/radarblock.h"
#include "systems/warpsystem.h"

#include <glm/geometric.hpp>
#include <algorithm>
#include <chrono>
#include <thread>

#include "devices/dmx512SerialDevice.h"
#include "devices/enttecDMXProDevice.h"
#include "devices/OSCDevice.h"
#include "devices/philipsHueV1Device.h"
#include "devices/sACNDMXDevice.h"
#include "devices/uDMXDevice.h"
#include "devices/virtualOutputDevice.h"
#ifdef HAVE_OPENSSL
#include "devices/philipsHueV2Device.h"
#endif

#include "hardwareMappingEffects.h"

HardwareController::~HardwareController()
{
    for (HardwareOutputDevice* device : devices) delete device;
    for (HardwareMappingState& state : states) delete state.effect;
    for (HardwareMappingEvent& event : events) delete event.effect;
}

void HardwareController::loadConfiguration(string filename, bool enable_output_devices)
{
    output_devices_enabled = enable_output_devices;

    FILE* f = fopen(filename.c_str(), "r");
    if (!f)
    {
        LOG(Info, "[hardware] ", filename, " not found. Not controlling external hardware.");
        return;
    }

    std::unordered_map<string, string> settings;
    string section = "";
    char buffer[8192];
    while (fgets(buffer, sizeof(buffer), f))
    {
        string line = string(buffer).strip();
        if (line.find("#") > -1) line = line.substr(0, line.find("#")).strip();
        if (line.startswith("[") && line.endswith("]"))
        {
            if (section != "")
            {
                handleConfig(section, settings);
                settings.clear();
            }

            section = line;
        }
        else if (line.find("=") > -1)
        {
            string key = line.substr(0, line.find("=")).strip();
            string value = line.substr(line.find("=") + 1).strip();
            settings[key] = value;
        }
    }
    if (section != "") handleConfig(section, settings);

    fclose(f);

    channels.resize(0);
    if (!output_devices_enabled)
    {
        size_t channel_count = 0;
        for (const auto& mapping : channel_mapping)
        {
            for (int channel : mapping.second)
            {
                if (channel >= 0)
                    channel_count = std::max(channel_count, static_cast<size_t>(channel + 1));
            }
        }
        channels.resize(channel_count, 0.0f);
        return;
    }

    for (HardwareOutputDevice* device : devices)
        channels.resize(channels.size() + device->getChannelCount(), 0.0f);

    LOG(Info, "[hardware] Subsystem initialized with: ", channels.size(), " channels");

    if (devices.size() < 1)
    {
        LOG(Info, "[hardware] List of available serial ports:");

        for (string port : SerialPort::getAvailablePorts())
            LOG(Info, "[hardware] ", port, " - ", SerialPort::getPseudoDriverName(port));
    }
}

void HardwareController::handleConfig(string section, std::unordered_map<string, string>& settings)
{
    if (section == "[hardware]")
    {
        if (!output_devices_enabled) return;

        HardwareOutputDevice* device = nullptr;

        if (settings["device"] == "")
            LOG(Error, "[hardware] No device definition in hardware.ini's [hardware] section");
        else if (settings["device"] == "DMX512SerialDevice")
            device = new DMX512SerialDevice();
        else if (settings["device"] == "EnttecDMXProDevice")
            device = new EnttecDMXProDevice();
        else if (settings["device"] == "VirtualOutputDevice")
            device = new VirtualOutputDevice();
        else if (settings["device"] == "sACNDevice")
            device = new StreamingAcnDMXDevice();
        else if (settings["device"] == "uDMXDevice")
            device = new UDMXDevice();
        else if (settings["device"] == "OSCDevice")
            device = new OSCDevice();
        else if (settings["device"] == "PhilipsHueV1Device")
            device = new PhilipsHueV1Device();
        else if (settings["device"] == "PhilipsHueV2Device")
#ifdef HAVE_OPENSSL
            device = new PhilipsHueV2Device();
#else
            LOG(Error, "[hardware] Philips Hue V2 hardware devices require SSL. Build EmptyEpsilon with the WITH_SSL=ON flag.");
#endif
        else
            LOG(Error, "[hardware] Unknown device definition in [hardware] section: ", settings["device"]);

        if (device)
        {
            if (!device->configure(settings))
            {
                LOG(Error, "[hardware] Failed to configure device: ", settings["device"]);
                delete device;
            }else{
                LOG(Info, "[hardware] New device: ", settings["device"], " with: ", device->getChannelCount(), " channels");
                devices.push_back(device);
            }
        }
    }
    else if(section == "[channel]")
    {
        if (settings["channel"] == "" || settings["name"] == "")
            LOG(Error, "[hardware] Incorrect properties in hardware.ini's [channel] section");
        else
        {
            channel_mapping[settings["name"]].clear();
            channel_mapping[settings["name"]].push_back((settings["channel"].toInt() - 1));
            LOG(Info, "[hardware] Channel #", settings["channel"], ": ", settings["name"]);
        }
    }
    else if(section == "[channels]")
    {
        for (std::pair<string, string> item : settings)
        {
            channel_mapping[item.first].clear();
            for (string number : item.second.split(","))
            {
                channel_mapping[item.first].push_back((number.strip().toInt() - 1));
                LOG(Info, "[hardware] Channel #", item.second, ": ", number);
            }
        }
    }
    else if(section == "[state]")
    {
        if (channel_mapping.find(settings["target"]) == channel_mapping.end())
            LOG(Error, "[hardware] Unknown target channel in hardware.ini: ", settings["target"]);
        else
        {
            addTargetOrder(settings["target"]);
            std::vector<int> channel_numbers = channel_mapping[settings["target"]];
            for (unsigned int idx = 0; idx < channel_numbers.size(); idx++)
            {
                std::unordered_map<string, string> per_channel_settings;

                for (std::pair<string, string> item : settings)
                {
                    std::vector<string> values = item.second.split(",");
                    per_channel_settings[item.first] = values[idx % values.size()].strip();
                }

                createNewHardwareMappingState(channel_numbers[idx], per_channel_settings);
            }
        }
    }
    else if(section == "[event]")
    {
        if (channel_mapping.find(settings["target"]) == channel_mapping.end())
            LOG(Error, "[hardware] Unknown target channel in hardware.ini: ", settings["target"]);
        else
        {
            addTargetOrder(settings["target"]);
            std::vector<int> channel_numbers = channel_mapping[settings["target"]];
            for (unsigned int idx = 0; idx < channel_numbers.size(); idx++)
            {
                std::unordered_map<string, string> per_channel_settings;

                for (std::pair<string, string> item : settings)
                {
                    std::vector<string> values = item.second.split(",");
                    per_channel_settings[item.first] = values[idx % values.size()].strip();
                }

                createNewHardwareMappingEvent(channel_numbers[idx], per_channel_settings);
            }
        }
    }
    else LOG(Error, "[hardware] Unknown section in hardware.ini: ", section);
}

void HardwareController::update(float delta)
{
    if (channels.size() < 1) return;
    for (float& value : channels) value = 0.0f;

    for (HardwareMappingState& state : states)
    {
        float value;
        bool active = false;
        if (getVariableValue(state.variable, value))
        {
            switch(state.compare_operator)
            {
            case HardwareMappingState::Less: active = value < state.compare_value; break;
            case HardwareMappingState::Greater: active = value > state.compare_value; break;
            case HardwareMappingState::Equal: active = value == state.compare_value; break;
            case HardwareMappingState::NotEqual: active = value != state.compare_value; break;
            }
        }

        if (active && state.channel_nr < static_cast<int>(channels.size()))
            channels[state.channel_nr] = state.effect->onActive();
        else state.effect->onInactive();
    }

    for (HardwareMappingEvent& event : events)
    {
        float value;
        bool trigger = false;

        if (getVariableValue(event.trigger_variable, value))
        {
            if (event.previous_valid)
            {
                switch(event.compare_operator)
                {
                case HardwareMappingEvent::Change:
                    if (fabs(event.previous_value - value) > 0.1f)
                        trigger = true;
                    break;
                case HardwareMappingEvent::Increase:
                    if (value > event.previous_value + 0.1f)
                        trigger = true;
                    break;
                case HardwareMappingEvent::Decrease:
                    if (value < event.previous_value - 0.1f)
                        trigger = true;
                    break;
                }
            }

            event.previous_value = value;
            event.previous_valid = true;
        }
        else event.previous_valid = false;

        if (trigger)
            event.timer.start(event.runtime);

        if (event.timer.isRunning() && event.channel_nr < static_cast<int>(channels.size()))
        {
            channels[event.channel_nr] = event.effect->onActive();
            // Reset the running state if it is expired.
            event.timer.isExpired();
        }
        else event.effect->onInactive();
    }

    int idx = 0;
    for (HardwareOutputDevice* device : devices)
    {
        for (int n = 0; n < device->getChannelCount(); n++)
            device->setChannelData(n, channels[idx++]);
    }
}

void HardwareController::shutdown()
{
    if (shutting_down) return;
    shutting_down = true;
    update(0.0f);
    for (HardwareOutputDevice* device : devices)
        device->flush();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
}

void HardwareController::addTargetOrder(const string& target)
{
    if (std::find(target_order.begin(), target_order.end(), target) == target_order.end())
        target_order.push_back(target);
}

void HardwareController::createNewHardwareMappingState(int channel_number, std::unordered_map<string, string>& settings)
{
    string condition = settings["condition"];

    HardwareMappingState state;
    state.variable = condition;
    state.compare_operator = HardwareMappingState::Greater;
    state.compare_value = 0.0f;
    state.channel_nr = channel_number;

    for (HardwareMappingState::EOperator compare_operator : {HardwareMappingState::Less, HardwareMappingState::Greater, HardwareMappingState::Equal, HardwareMappingState::NotEqual})
    {
        string compare_string = "<";

        switch(compare_operator)
        {
        case HardwareMappingState::Less: compare_string = "<"; break;
        case HardwareMappingState::Greater: compare_string = ">"; break;
        case HardwareMappingState::Equal: compare_string = "=="; break;
        case HardwareMappingState::NotEqual: compare_string = "!="; break;
        }

        if (condition.find(compare_string) > -1)
        {
            state.variable = condition.substr(0, condition.find(compare_string)).strip();
            state.compare_operator = compare_operator;
            state.compare_value = condition.substr(static_cast<int>(condition.find(compare_string) + compare_string.length())).strip().toFloat();
        }
    }

    state.effect = createEffect(settings);

    if (state.effect)
    {
        LOG(Debug, "[hardware] New hardware state: ", state.channel_nr, ":", state.variable, " ", state.compare_operator, " ", state.compare_value);
        states.push_back(state);
    }
}

void HardwareController::createNewHardwareMappingEvent(int channel_number, std::unordered_map<string, string>& settings)
{
    string trigger = settings["trigger"];

    HardwareMappingEvent event;
    event.compare_operator = HardwareMappingEvent::Change;

    if (trigger.startswith("<"))
    {
        event.compare_operator = HardwareMappingEvent::Decrease;
        trigger = trigger.substr(1).strip();
    }

    if (trigger.startswith(">"))
    {
        event.compare_operator = HardwareMappingEvent::Increase;
        trigger = trigger.substr(1).strip();
    }

    event.trigger_variable = trigger;
    event.channel_nr = channel_number;
    event.runtime = settings["runtime"].toFloat();
    event.previous_valid = false;
    event.previous_value = 0.0f;

    event.effect = createEffect(settings);
    if (event.effect)
    {
        LOG(Debug, "[hardware] New event: ", event.channel_nr, ":", event.trigger_variable, " ", event.compare_operator);
        events.push_back(event);
    }
}

HardwareMappingEffect* HardwareController::createEffect(std::unordered_map<string, string>& settings)
{
    HardwareMappingEffect* effect = nullptr;
    string effect_name = settings["effect"].lower();

    /// static: Effect permanently stays at its value.
    /// value: Required. The effect's value.
    if (effect_name == "static" || effect_name == "")
        effect = new HardwareMappingEffectStatic();
    /// glow: Effect gradually pulses on and off on a period.
    /// min_value: Optional. The effect's minimum value, default 0.0.
    /// max_value: Optional. The effect's maximum value, default 1.0.
    /// time: Required. The effect's half-cycle period (from off to on, or vice
    /// versa, but not both) in seconds.
    else if (effect_name == "glow")
        effect = new HardwareMappingEffectGlow();
    /// blink: Effect blinks on and off on a period.
    /// on_value: Optional. The effect's value for the "on" cycle, default 1.0.
    /// off_value: Optional. The effect's value for the "off" cycle, default
    /// 0.0.
    /// on_time: Required. The effect's "on" cycle period, in seconds.
    /// off_time: Required. The effect's "off" cycle period, in seconds.
    else if (effect_name == "blink")
        effect = new HardwareMappingEffectBlink();
    /// noise: Effect constantly transitions between randomly selected values.
    /// min_value: Optional. The effect's minimum value, default 0.0.
    /// max_value: Optional. The effect's maximum value, default 1.0.
    /// smoothness: Optional. The effect's cycle period between values, in
    /// seconds. The value transitions linearly across this period. Default 0.0.
    else if (effect_name == "noise")
        effect = new HardwareMappingEffectNoise();
    /// variable: Effect is defined in hardware.ini. At least one of condition,
    /// trigger, or input must be provided.
    /// condition: The value of a state on this player ship required for the
    /// effect to fire. Takes a variable (such as Always, HasShip, Hull, etc.),
    /// and optionally an operator (< for less than, > for greater than, == for
    /// equation, != for inequation) and comparison value. For example, "Always"
    /// is a valid condition value by itself (always fire), as is "Hull < 50"
    /// (fire only while Hull < 50, and stop firing when Hull >= 50).
    /// trigger: An event on this player ship that causes the effect to fire.
    /// Takes a variable that has a value that can change (such as Hull,
    /// Shield0, etc.) and optionally a change indicator prefix (i.e. "<Hull"
    /// triggers when Hull decreases, ">Hull" triggers when Hull increases).
    /// input: The input value to transform into the effect value.
    /// min_input: Optional. Minimum input clamp value, default 0.0.
    /// max_input: Optional. Maximum input clamp value, default 1.0.
    /// min_output: Optional. Maximum output clamp value, default 0.0.
    /// max_output: Optional. Maximum output clamp value, default 1.0.
    else if (effect_name == "variable")
        effect = new HardwareMappingEffectVariable(this);

    if (!effect)
    {
        LOG(Error, "[hardware] Unknown effect: ", settings["effect"]);
        return nullptr;
    }

    if (effect->configure(settings)) return effect;
    delete effect;
    return nullptr;
}

#define SHIP_VARIABLE(name, COMP, formula) if (variable_name == name) { if (auto c = ship.getComponent<COMP>()) { value = (formula); return true; } return false; }
#define SHIP_VARIABLE2(name, formula) if (variable_name == name) { if (c) { value = (formula); return true; } return false; }
bool HardwareController::getVariableValue(string variable_name, float& value)
{
    auto ship = my_spaceship;
    if (!ship)
    {
        for (auto [entity, pc] : sp::ecs::Query<PlayerControl>())
        {
            ship = entity;
            break;
        }
    }

    /// Always: Always returns 1.0.
    if (variable_name == "Always")
    {
        value = 1.0f;
        return true;
    }

    /// HasShip: Returns 1.0 if a player ship is active, otherwise 0.0.
    if (variable_name == "HasShip")
    {
        value = static_cast<bool>(ship) ? 1.0f : 0.0f;
        return true;
    }

    /// RunningScenario: Returns 1.0 while a scenario is loaded and running,
    /// otherwise 0.0.
    if (variable_name == "RunningScenario")
    {
        value = gameGlobalInfo && gameGlobalInfo->scenario_running ? 1.0f : 0.0f;
        return true;
    }
    /// ShuttingDown: Returns 1.0 only during the final hardware shutdown flush,
    /// otherwise 0.0.
    if (variable_name == "ShuttingDown")
    {
        value = shutting_down ? 1.0f : 0.0f;
        return true;
    }
    /// Victory: Returns 1.0 if a victory faction has been declared, otherwise
    /// 0.0.
    if (variable_name == "Victory")
    {
        value = gameGlobalInfo && gameGlobalInfo->getVictoryFaction() ? 1.0f : 0.0f;
        return true;
    }
    /// GamePaused: Returns 1.0 if the local game is paused (game speed is 0),
    /// otherwise 0.0.
    if (variable_name == "GamePaused")
    {
        value = engine && engine->getGameSpeed() <= 0.0f ? 1.0f : 0.0f;
        return true;
    }

    static const struct { CrewPosition position; const char* name; } station_hooks[] = {
        { CrewPosition::helmsOfficer, "Helms" },
        { CrewPosition::weaponsOfficer, "Weapons" },
        { CrewPosition::engineering, "Engineering" },
        { CrewPosition::scienceOfficer, "Science" },
        { CrewPosition::relayOfficer, "Relay" },
        { CrewPosition::tacticalOfficer, "Tactical" },
        { CrewPosition::engineeringPlus, "EngineeringPlus" },
        { CrewPosition::operationsOfficer, "Operations" },
        { CrewPosition::singlePilot, "SinglePilot" },
        { CrewPosition::beamWeaponsOfficer, "BeamWeapons" },
        { CrewPosition::missileWeaponsOfficer, "MissileWeapons" },
        { CrewPosition::damageControl, "DamageControl" },
        { CrewPosition::powerManagement, "PowerManagement" },
        { CrewPosition::databaseView, "Database" },
        { CrewPosition::dockingBay, "DockingBay" },
        { CrewPosition::strategicMap, "StrategicMap" },
        { CrewPosition::commsOnly, "Comms" },
        { CrewPosition::shipLog, "ShipLog" },
        { CrewPosition::radarOfficer, "Radar" },
        { CrewPosition::probeCamera, "ProbeCamera" },
        { CrewPosition::targetAnalysis, "TargetAnalysis" },
        { CrewPosition::briefing, "Briefing" },
        { CrewPosition::droneOperations, "DroneOperations" },
        { CrewPosition::blinkenlights, "Blinkenlights" },
    };
    for (const auto& station : station_hooks)
    {
        /// Station<Name> (StationHelms, StationWeapons, etc.): Returns 1.0 if
        /// the local player has that station position assigned on any monitor,
        /// otherwise 0.0.
        if (variable_name == "Station" + string(station.name))
        {
            value = my_player_info && my_player_info->hasPosition(station.position) ? 1.0f : 0.0f;
            return true;
        }
    }
    /// MainScreen: Returns 1.0 if the local player has the main screen view
    /// enabled on any monitor, otherwise 0.0.
    if (variable_name == "MainScreen")
    {
        value = my_player_info && my_player_info->main_screen != 0 ? 1.0f : 0.0f;
        return true;
    }
    /// MainScreenControl: Returns 1.0 if main screen controls are enabled on
    /// any monitor for the local player, otherwise 0.0.
    if (variable_name == "MainScreenControl")
    {
        value = my_player_info && my_player_info->main_screen_control != 0 ? 1.0f : 0.0f;
        return true;
    }

    /// Hull: Remaining hull percentage, from 0.0 to 100.0.
    SHIP_VARIABLE("Hull", Hull, static_cast<float>(c->percentage()));
    /// HullHit: Hull impact indicator, decaying from 1.0 (just hit) to 0.0 (no
    /// hit).
    SHIP_VARIABLE("HullHit", Hull, std::clamp(c->damage_indicator / 1.5f, 0.0f, 1.0f));
    /// Energy: Remaining reactor energy percentage, from 0.0 to 100.0.
    SHIP_VARIABLE("Energy", Reactor, static_cast<float>(c->energyPercentage()));
    /// FrontShield: Alias for Shield0.
    SHIP_VARIABLE("FrontShield", Shields, c->entries.size() > 0 ? c->entries[0].percentage() : 0.0f);
    /// Shield0: First shield segment level as a percentage, from 0.0 to 100.0.
    /// On ships with 2 segments, this is the front shield. Returns 0.0 if no
    /// shield segments exist.
    SHIP_VARIABLE("Shield0", Shields, c->entries.size() > 0 ? c->entries[0].percentage() : 0.0f);
    /// RearShield: Alias of Shield1.
    SHIP_VARIABLE("RearShield", Shields, c->entries.size() > 1 ? c->entries[1].percentage() : 0.0f);
    /// Shield1: Second shield segment level as a percentage, from 0.0 to 100.0.
    /// On ships with 2 segments, this is the rear shield. Returns 0.0 if no
    /// shield segment exists at this index.
    SHIP_VARIABLE("Shield1", Shields, c->entries.size() > 1 ? c->entries[1].percentage() : 0.0f);
    /// Shield2: Third shield segment level as a percentage, from 0.0 to 100.0.
    /// Returns 0.0 if no shield segment exists at this index.
    SHIP_VARIABLE("Shield2", Shields, c->entries.size() > 2 ? c->entries[2].percentage() : 0.0f);
    /// Shield3: Fourth shield segment level as a percentage, from 0.0 to 100.0.
    /// Returns 0.0 if no shield segment exists at this index.
    SHIP_VARIABLE("Shield3", Shields, c->entries.size() > 3 ? c->entries[3].percentage() : 0.0f);
    /// Shield4: Fifth shield segment level as a percentage, from 0.0 to 100.0.
    /// Returns 0.0 if no shield segment exists at this index.
    SHIP_VARIABLE("Shield4", Shields, c->entries.size() > 4 ? c->entries[4].percentage() : 0.0f);
    /// Shield5: Sixth shield segment level as a percentage, from 0.0 to 100.0.
    /// Returns 0.0 if no shield segment exists at this index.
    SHIP_VARIABLE("Shield5", Shields, c->entries.size() > 5 ? c->entries[5].percentage() : 0.0f);
    /// Shield6: Seventh shield segment level as a percentage, from 0.0 to 100.0.
    /// Returns 0.0 if no shield segment exists at this index.
    SHIP_VARIABLE("Shield6", Shields, c->entries.size() > 6 ? c->entries[6].percentage() : 0.0f);
    /// Shield7: Eighth shield segment level as a percentage, from 0.0 to 100.0.
    /// Returns 0.0 if no shield segment exists at this index.
    SHIP_VARIABLE("Shield7", Shields, c->entries.size() > 7 ? c->entries[7].percentage() : 0.0f);
    /// ShieldsUp: Returns 1.0 if shields are active, otherwise 0.0.
    SHIP_VARIABLE("ShieldsUp", Shields, c->active ? 1.0f : 0.0f);
    /// ShieldsCalibrating: Remaining shield calibration delay as a fraction,
    /// from 0.0 (calibrated) to 1.0 (calibration delay just started).
    SHIP_VARIABLE("ShieldsCalibrating", Shields, c->calibration_delay / c->calibration_time);
    /// ShieldFrequency: Shield frequency mapped from 0..20 to 0.0..1.0.
    /// Returns 0.0 if no shield frequency is set.
    SHIP_VARIABLE("ShieldFrequency", Shields, c->frequency >= 0 ? static_cast<float>(c->frequency) / static_cast<float>(BeamWeaponSys::max_frequency) : 0.0f);
    /// ShieldSegmentCount: Number of shield segments on the ship.
    SHIP_VARIABLE("ShieldSegmentCount", Shields, static_cast<float>(c->entries.size()));
    /// ShieldHit: Highest shield hit effect across all shield segments, from 0.0
    /// (none) to 1.0 (just hit).
    if (variable_name == "ShieldHit")
    {
        if (auto c = ship.getComponent<Shields>())
        {
            float highest = 0.0f;
            for (auto& entry : c->entries)
                if (entry.hit_effect > highest) highest = entry.hit_effect;
            value = highest;
            return true;
        }
        return false;
    }
    /// ShieldHit0: First shield segment's hit effect, from 0.0 (none) to 1.0
    /// (just hit). On ships with 2 segments, this is the front shield.
    SHIP_VARIABLE("ShieldHit0", Shields, c->entries.size() > 0 ? c->entries[0].hit_effect : 0.0f);
    /// ShieldHit1: Second shield segment's hit effect. On ships with 2 segments,
    /// this is the rear shield. Returns 0.0 if no segment exists at this index.
    SHIP_VARIABLE("ShieldHit1", Shields, c->entries.size() > 1 ? c->entries[1].hit_effect : 0.0f);
    /// ShieldHit2: Third shield segment's hit effect. Returns 0.0 if no segment
    /// exists at this index.
    SHIP_VARIABLE("ShieldHit2", Shields, c->entries.size() > 2 ? c->entries[2].hit_effect : 0.0f);
    /// ShieldHit3: Fourth shield segment's hit effect. Returns 0.0 if no segment
    /// exists at this index.
    SHIP_VARIABLE("ShieldHit3", Shields, c->entries.size() > 3 ? c->entries[3].hit_effect : 0.0f);
    /// ShieldHit4: Fifth shield segment's hit effect. Returns 0.0 if no segment
    /// exists at this index.
    SHIP_VARIABLE("ShieldHit4", Shields, c->entries.size() > 4 ? c->entries[4].hit_effect : 0.0f);
    /// ShieldHit5: Sixth shield segment's hit effect. Returns 0.0 if no segment
    /// exists at this index.
    SHIP_VARIABLE("ShieldHit5", Shields, c->entries.size() > 5 ? c->entries[5].hit_effect : 0.0f);
    /// ShieldHit6: Seventh shield segment's hit effect. Returns 0.0 if no segment
    /// exists at this index.
    SHIP_VARIABLE("ShieldHit6", Shields, c->entries.size() > 6 ? c->entries[6].hit_effect : 0.0f);
    /// ShieldHit7: Eighth shield segment's hit effect. Returns 0.0 if no segment
    /// exists at this index.
    SHIP_VARIABLE("ShieldHit7", Shields, c->entries.size() > 7 ? c->entries[7].hit_effect : 0.0f);
    /// ImpulseRequest: Requested impulse throttle, from -1.0 (full reverse) to
    /// 1.0 (full forward), before system effectiveness is applied.
    SHIP_VARIABLE("ImpulseRequest", ImpulseEngine, c->request);
    /// Impulse: Actual impulse throttle, from -1.0 (full reverse) to 1.0 (full
    /// forward), multiplied by the Impulse system's effectiveness.
    SHIP_VARIABLE("Impulse", ImpulseEngine, c->actual * c->getSystemEffectiveness());
    /// WarpRequest: Requested warp factor as a fraction of the warp drive's
    /// maximum level, from 0.0 to 1.0.
    SHIP_VARIABLE("WarpRequest", WarpDrive, c->max_level > 0 ? static_cast<float>(c->request) / static_cast<float>(c->max_level) : 0.0f);
    /// Warp: Current warp factor, from 0.0 to the warp drive's maximum level,
    /// multiplied by the Warp system's effectiveness.
    SHIP_VARIABLE("Warp", WarpDrive, c->current * c->getSystemEffectiveness());
    /// CombatManeuverCharge: Remaining combat maneuver charge, from 0.0 to 1.0.
    SHIP_VARIABLE("CombatManeuverCharge", CombatManeuveringThrusters, c->charge);
    /// BoostActive: Current forward boost amount, from 0.0 to 1.0.
    SHIP_VARIABLE("BoostActive", CombatManeuveringThrusters, c->boost.active);
    /// BoostRequest: Requested forward boost amount, from 0.0 to 1.0.
    SHIP_VARIABLE("BoostRequest", CombatManeuveringThrusters, c->boost.request);
    /// StrafeActive: Current strafe amount, from -1.0 to 1.0, where positive
    /// values strafe right and negative values strafe left.
    SHIP_VARIABLE("StrafeActive", CombatManeuveringThrusters, c->strafe.active);
    /// StrafeRequest: Requested strafe amount, from -1.0 to 1.0.
    SHIP_VARIABLE("StrafeRequest", CombatManeuveringThrusters, c->strafe.request);
    /// ManeuverRequest: Direct rotation request, from -1.0 to 1.0, or 0.0 if no
    /// direct rotation request is active.
    if (variable_name == "ManeuverRequest")
    {
        if (auto c = ship.getComponent<ManeuveringThrusters>())
        {
            value = c->rotation_request == std::numeric_limits<float>::min() ? 0.0f : c->rotation_request;
            return true;
        }
        return false;
    }
    /// Speed: Forward velocity as a fraction of maximum impulse speed, from -1.0
    /// (full reverse) to 1.0 (full forward).
    if (variable_name == "Speed")
    {
        auto transform = ship.getComponent<sp::Transform>();
        auto physics = ship.getComponent<sp::Physics>();
        auto engine = ship.getComponent<ImpulseEngine>();
        if (!transform || !physics || !engine)
            return false;

        glm::vec2 forward = vec2FromAngle(transform->getRotation());
        float forward_speed = glm::dot(physics->getVelocity(), forward);
        float max_speed = forward_speed >= 0.0f ? engine->max_speed_forward : engine->max_speed_reverse;
        value = max_speed > 0.0f ? std::clamp(forward_speed / max_speed, -1.0f, 1.0f) : 0.0f;
        return true;
    }
    /// Velocity: Total velocity magnitude as a fraction of maximum forward
    /// impulse speed, from 0.0 to 1.0.
    if (variable_name == "Velocity")
    {
        auto physics = ship.getComponent<sp::Physics>();
        auto engine = ship.getComponent<ImpulseEngine>();
        if (!physics || !engine)
            return false;

        value = engine->max_speed_forward > 0.0f ? std::clamp(glm::length(physics->getVelocity()) / engine->max_speed_forward, 0.0f, 1.0f) : 0.0f;
        return true;
    }
    /// AngularVelocity: Rotation speed as a fraction of maximum turn speed, from
    /// -1.0 to 1.0.
    if (variable_name == "AngularVelocity")
    {
        auto physics = ship.getComponent<sp::Physics>();
        auto thrusters = ship.getComponent<ManeuveringThrusters>();
        if (!physics || !thrusters)
            return false;

        value = thrusters->speed > 0.0f ? std::clamp(physics->getAngularVelocity() / thrusters->speed, -1.0f, 1.0f) : 0.0f;
        return true;
    }
    /// Docking: Returns 1.0 if the ship is in the process of docking, but
    /// hasn't docked yet, otherwise 0.0.
    SHIP_VARIABLE("Docking", DockingPort, c->state == DockingPort::State::Docking ? 1.0f : 0.0f);
    /// Docked: Returns 1.0 if the ship is docked, otherwise 0.0.
    SHIP_VARIABLE("Docked", DockingPort, c->state == DockingPort::State::Docked ? 1.0f : 0.0f);
    /// DockingBayOccupied: Number of berths currently occupied by a docked ship
    /// in the ship's docking bay.
    if (variable_name == "DockingBayOccupied")
    {
        if (auto c = ship.getComponent<DockingBay>())
        {
            int occupied = 0;
            for (auto& berth : c->berths)
                if (berth.docked_entity) occupied++;
            value = static_cast<float>(occupied);
            return true;
        }
        return false;
    }
    /// DockingBayCapacity: Total number of berths in the ship's docking bay.
    if (variable_name == "DockingBayCapacity")
    {
        if (auto c = ship.getComponent<DockingBay>())
        {
            value = static_cast<float>(c->berths.size());
            return true;
        }
        return false;
    }
    /// DockingBayOccupiedFraction: Occupied berths as a fraction of the ship's
    /// total docking bay capacity, from 0.0 to 1.0. Returns 0.0 if capacity is 0.
    if (variable_name == "DockingBayOccupiedFraction")
    {
        if (auto c = ship.getComponent<DockingBay>())
        {
            int occupied = 0;
            for (auto& berth : c->berths)
                if (berth.docked_entity) occupied++;
            value = c->berths.empty() ? 0.0f : static_cast<float>(occupied) / static_cast<float>(c->berths.size());
            return true;
        }
        return false;
    }
    /// DockingBayMoving: Returns 1.0 while a ship is moving between berths in
    /// the ship's docking bay, otherwise 0.0.
    if (variable_name == "DockingBayMoving")
    {
        if (auto c = ship.getComponent<DockingBay>())
        {
            value = 0.0f;
            for (auto& berth : c->berths)
            {
                if (berth.move_target_berth >= 0 || berth.move_progress > 0.0f)
                {
                    value = 1.0f;
                    break;
                }
            }
            return true;
        }
        return false;
    }
    /// DockingBayMoveProgress: Progress of the active berth move in the ship's
    /// docking bay, from 0.0 (just started) to 1.0 (complete). Returns 0.0 when
    /// no berth move is active.
    if (variable_name == "DockingBayMoveProgress")
    {
        if (auto c = ship.getComponent<DockingBay>())
        {
            value = 0.0f;
            for (auto& berth : c->berths)
            {
                if (berth.move_target_berth >= 0 && berth.move_time > 0.0f)
                    value = std::max(value, std::clamp(berth.move_progress / berth.move_time, 0.0f, 1.0f));
            }
            return true;
        }
        return false;
    }
    /// InNebula: Returns 1.0 if the ship is inside a radar-blocked area, such as
    /// a nebula, otherwise 0.0.
    SHIP_VARIABLE("InNebula", sp::Transform, RadarBlockSystem::inRadarBlock(c->getPosition()) ? 1.0f : 0.0f);
    /// IsJammed: Returns 1.0 if the ship is inside a warp jammer's radius,
    /// otherwise 0.0.
    SHIP_VARIABLE("IsJammed", sp::Transform, c && WarpSystem::isWarpJammed(ship) ? 1.0f : 0.0f);
    /// JumpCharge: Jump drive charge as a fraction of its maximum jump distance,
    /// from 0.0 to 1.0.
    SHIP_VARIABLE("JumpCharge", JumpDrive, c->max_distance > 0.0f ? c->charge / c->max_distance : 0.0f);
    /// JumpDistance: Currently selected jump distance as a fraction of the jump
    /// drive's maximum distance, from 0.0 to 1.0.
    SHIP_VARIABLE("JumpDistance", JumpDrive, c->max_distance > 0.0f ? c->distance / c->max_distance : 0.0f);
    /// JumpDelay: Remaining jump activation delay as a fraction of the configured
    /// activation delay, from 0.0 (ready or not jumping) to 1.0 (delay just
    /// started).
    SHIP_VARIABLE("JumpDelay", JumpDrive, c->activation_delay > 0.0f ? c->delay / c->activation_delay : 0.0f);
    /// Jumping: Returns 1.0 while the jump drive is preparing to jump (before
    /// the jump occurs), otherwise 0.0.
    SHIP_VARIABLE("Jumping", JumpDrive, c->delay > 0.0f ? 1.0f : 0.0f);
    /// Jumped: Returns 1.0 while the ship's post-jump effect is active,
    /// otherwise 0.0.
    SHIP_VARIABLE("Jumped", JumpDrive, c->just_jumped > 0.0f ? 1.0f : 0.0f);
    /// Alert: Returns 1.0 if the ship's alert level is not "Normal", otherwise
    /// 0.0.
    SHIP_VARIABLE("Alert", PlayerControl, c->alert_level != AlertLevel::Normal ? 1.0f : 0.0f);
    /// YellowAlert: Returns 1.0 if the ship's alert level is "Yellow alert",
    /// otherwise 0.0.
    SHIP_VARIABLE("YellowAlert", PlayerControl, c->alert_level == AlertLevel::YellowAlert ? 1.0f : 0.0f);
    /// RedAlert: Returns 1.0 if the ship's alert level is "Red alert", otherwise
    /// 0.0.
    SHIP_VARIABLE("RedAlert", PlayerControl, c->alert_level == AlertLevel::RedAlert ? 1.0f : 0.0f);
    /// SelfDestruct: Returns 1.0 if the ship's self-destruct system is active,
    /// whether awaiting authorization codes or counting down, otherwise 0.0.
    SHIP_VARIABLE("SelfDestruct", SelfDestruct, c->active ? 1.0f : 0.0f);
    /// SelfDestructConfirmed: Number of self-destruct authorization codes that
    /// have been confirmed, from 0.0 to 3.0.
    SHIP_VARIABLE("SelfDestructConfirmed", SelfDestruct, static_cast<float>((c->confirmed[0] ? 1 : 0) + (c->confirmed[1] ? 1 : 0) + (c->confirmed[2] ? 1 : 0)));
    /// SelfDestructConfirmedFraction: Fraction of self-destruct authorization
    /// codes that have been confirmed, from 0.0 to 1.0.
    SHIP_VARIABLE("SelfDestructConfirmedFraction", SelfDestruct, static_cast<float>((c->confirmed[0] ? 1 : 0) + (c->confirmed[1] ? 1 : 0) + (c->confirmed[2] ? 1 : 0)) / static_cast<float>(SelfDestruct::max_codes));
    /// SelfDestructCountingDown: Returns 1.0 once all authorization codes have
    /// been confirmed and the countdown has started, otherwise 0.0.
    SHIP_VARIABLE("SelfDestructCountingDown", SelfDestruct, c->countdown > 0.0f ? 1.0f : 0.0f);
    /// SelfDestructCountdownValue: Remaining self-destruct countdown in seconds.
    /// Returns 0.0 while awaiting authorization codes or when inactive.
    SHIP_VARIABLE("SelfDestructCountdownValue", SelfDestruct, c->countdown);
    /// SelfDestructCountdown: Remaining self-destruct countdown as a fraction of
    /// the configured countdown (the self_destruct_countdown preference), from
    /// 0.0 to 1.0. Returns 0.0 while awaiting authorization codes.
    SHIP_VARIABLE("SelfDestructCountdown", SelfDestruct, c->countdown / PreferencesManager::get("self_destruct_countdown", "10").toFloat());
    /// BeingHailed: Returns 1.0 if the ship is being hailed by another ship or
    /// the GM, otherwise 0.0.
    SHIP_VARIABLE("BeingHailed", CommsTransmitter, (c->state == CommsTransmitter::State::BeingHailed || c->state == CommsTransmitter::State::BeingHailedByGM) ? 1.0f : 0.0f);
    /// CommsOpening: Returns 1.0 while a comms channel is opening, otherwise 0.0.
    SHIP_VARIABLE("CommsOpening", CommsTransmitter, c->state == CommsTransmitter::State::OpeningChannel ? 1.0f : 0.0f);
    /// CommsOpeningProgress: Progress of the comms channel opening, from 0.0
    /// (just started) to 1.0 (ready). Returns 0.0 when not opening a channel.
    SHIP_VARIABLE("CommsOpeningProgress", CommsTransmitter, c->state == CommsTransmitter::State::OpeningChannel && CommsSystem::channel_open_time > 0.0f ? std::clamp(1.0f - c->open_delay / CommsSystem::channel_open_time, 0.0f, 1.0f) : 0.0f);
    /// CommsOpen: Returns 1.0 while a comms channel is open with another ship,
    /// player, or the GM, otherwise 0.0.
    SHIP_VARIABLE("CommsOpen", CommsTransmitter, (c->state == CommsTransmitter::State::ChannelOpen || c->state == CommsTransmitter::State::ChannelOpenPlayer || c->state == CommsTransmitter::State::ChannelOpenGM) ? 1.0f : 0.0f);
    /// Scanning: Returns 1.0 while a science scan is in progress, otherwise 0.0.
    SHIP_VARIABLE("Scanning", ScienceScanner, c->delay > 0.0f ? 1.0f : 0.0f);
    /// ScanProgress: Progress of the current science scan, from 0.0 (just
    /// started) to 1.0 (complete). Returns 0.0 when no scan is in progress.
    SHIP_VARIABLE("ScanProgress", ScienceScanner, (c->delay > 0.0f && c->max_scanning_delay > 0.0f) ? std::clamp(1.0f - c->delay / c->max_scanning_delay, 0.0f, 1.0f) : 0.0f);
    /// HasScanTarget: Returns 1.0 if the ship's science scanner has a target
    /// selected, otherwise 0.0.
    SHIP_VARIABLE("HasScanTarget", ScienceScanner, c->target ? 1.0f : 0.0f);
    /// HasAnalysisTarget: Returns 1.0 if the ship has a target selected for
    /// detailed analysis, otherwise 0.0.
    if (variable_name == "HasAnalysisTarget")
    {
        value = 0.0f;
        if (auto c = ship.getComponent<AnalysisTarget>())
            value = c->entity ? 1.0f : 0.0f;
        return true;
    }
    /// ProbeStock: Number of scan probes remaining in the ship's launcher.
    SHIP_VARIABLE("ProbeStock", ScanProbeLauncher, static_cast<float>(c->stock));
    /// ProbeMax: Maximum number of scan probes the ship's launcher can hold.
    SHIP_VARIABLE("ProbeMax", ScanProbeLauncher, static_cast<float>(c->max));
    /// ProbeStockFraction: Remaining scan probes as a fraction of maximum
    /// capacity, from 0.0 to 1.0. Returns 0.0 if maximum capacity is 0.
    SHIP_VARIABLE("ProbeStockFraction", ScanProbeLauncher, c->max > 0 ? static_cast<float>(c->stock) / static_cast<float>(c->max) : 0.0f);
    /// DroneLinked: Returns 1.0 if the ship is currently linked to a drone,
    /// otherwise 0.0.
    if (variable_name == "DroneLinked")
    {
        value = 0.0f;
        if (auto c = ship.getComponent<DroneLink>())
            value = c->linked_drone ? 1.0f : 0.0f;
        return true;
    }
    /// UtilityBeamActive: Returns 1.0 if the Utility Beam is active, otherwise
    /// 0.0.
    if (auto mounts = ship.getComponent<Mounts>())
    {
        for (auto& m : mounts->mounts)
        {
            if (m.type == MountType::UtilityBeam)
            {
                if (variable_name == "UtilityBeamActive") { value = m.active ? 1.0f : 0.0f; return true; }
                /// UtilityBeamFiring: Returns 1.0 if the Utility Beam is active and
                /// firing at a target, otherwise 0.0.
                if (variable_name == "UtilityBeamFiring") { value = m.is_firing ? 1.0f : 0.0f; return true; }
                /// UtilityBeamCooldown: Remaining Utility Beam cooldown as a
                /// fraction of its cycle time, from 0.0 to 1.0.
                if (variable_name == "UtilityBeamCooldown") { value = m.cycle_time > 0.0f ? m.cooldown / m.cycle_time : 0.0f; return true; }
                break;
            }
        }
    }

    /// BeamFiring: Returns 1.0 if any beam weapon mount is firing or cooling
    /// down after firing, otherwise 0.0.
    if (variable_name == "BeamFiring")
    {
        value = 0.0f;
        if (auto mounts = ship.getComponent<Mounts>())
        {
            for (auto& m : mounts->mounts)
            {
                if (m.type == MountType::BeamWeapon && m.cooldown > 0.0f)
                {
                    value = 1.0f;
                    break;
                }
            }
        }
        return true;
    }

    for (unsigned int n = 0; n < 16; n++)
    {
        if (auto mounts = ship.getComponent<Mounts>())
        {
            unsigned int count = 0;
            for (auto& m : mounts->mounts)
            {
                if (m.type != MountType::BeamWeapon) continue;
                if (count == n)
                {
                    /// BeamCooldown0 to BeamCooldown15: Remaining cooldown of the
                    /// given beam weapon mount as a fraction of its cycle time, from
                    /// 0.0 (ready) to 1.0 (just fired). Mounts are numbered from 0 in
                    /// mount order.
                    if (variable_name == "BeamCooldown" + string(n)) { value = m.cycle_time > 0.0f ? std::clamp(m.cooldown / m.cycle_time, 0.0f, 1.0f) : 0.0f; return true; }
                    break;
                }
                count++;
            }
        }
    }

    /// BeamFrequency: Beam weapon frequency, mapped from 0..20 to 0.0..1.0.
    SHIP_VARIABLE("BeamFrequency", BeamWeaponSys, c->frequency / static_cast<float>(BeamWeaponSys::max_frequency));
    /// BeamFiringEnabled: Returns 1.0 if beam weapons are enabled and allowed to
    /// fire, or 0.0 if disabled by the beam safety.
    SHIP_VARIABLE("BeamFiringEnabled", BeamWeaponSys, c->is_firing_enabled ? 1.0f : 0.0f);

    for (unsigned int n = 0; n < 16; n++)
    {
        if (auto mounts = ship.getComponent<Mounts>())
        {
            unsigned int count = 0;
            for (auto& m : mounts->mounts)
            {
                if (m.type != MountType::MissileWeapon) continue;
                if (count == n)
                {
                    /// TubeLoaded0 to TubeLoaded15: Returns 1.0 if the given missile
                    /// tube's state is Loaded, otherwise 0.0. Tubes are numbered from 0
                    /// in mount order.
                    if (variable_name == "TubeLoaded" + string(n)) { value = m.state == MountState::Loaded ? 1.0f : 0.0f; return true; }
                    /// TubeLoading0 to TubeLoading15: Returns 1.0 if the given missile
                    /// tube's state is Loading, otherwise 0.0.
                    if (variable_name == "TubeLoading" + string(n)) { value = m.state == MountState::Loading ? 1.0f : 0.0f; return true; }
                    /// TubeUnloading0 to TubeUnloading15: Returns 1.0 if the given missile
                    /// tube's state is Unloading, otherwise 0.0.
                    if (variable_name == "TubeUnloading" + string(n)) { value = m.state == MountState::Unloading ? 1.0f : 0.0f; return true; }
                    /// TubeFiring0 to TubeFiring15: Returns 1.0 if the given missile
                    /// tube's state is Firing, otherwise 0.0.
                    if (variable_name == "TubeFiring" + string(n)) { value = m.state == MountState::Firing ? 1.0f : 0.0f; return true; }
                    /// TubeFired0 to TubeFired15: Returns 1.0 for a brief pulse after
                    /// the given missile tube launches a missile, otherwise 0.0.
                    if (variable_name == "TubeFired" + string(n)) { value = m.fired_delay > 0.0f ? 1.0f : 0.0f; return true; }
                    /// TubeEmpty0 to TubeEmpty15: Returns 1.0 if the given missile
                    /// tube's state is Empty, otherwise 0.0. Tubes that are in this
                    /// state with fired_delay active are still reported as empty.
                    if (variable_name == "TubeEmpty" + string(n)) { value = m.state == MountState::Empty ? 1.0f : 0.0f; return true; }
                    /// TubeProgress0 to TubeProgress15: Progress of the given missile
                    /// tube's loading or unloading cycle, from 0.0 (just started) to 1.0
                    /// (complete). Returns 0.0 when not loading or unloading.
                    if (variable_name == "TubeProgress" + string(n))
                    {
                        value = 0.0f;
                        if ((m.state == MountState::Loading || m.state == MountState::Unloading) && m.load_time > 0.0f)
                            value = 1.0f - std::clamp(m.delay / m.load_time, 0.0f, 1.0f);
                        return true;
                    }
                    break;
                }
                count++;
            }
        }
    }

    /// MissileStorage: Total number of missiles in storage across all types.
    if (variable_name == "MissileStorage")
    {
        if (auto tubes = ship.getComponent<MissileTubes>())
        {
            int total = 0;
            for (int amount : tubes->storage)
                if (amount > 0) total += amount;
            value = static_cast<float>(total);
            return true;
        }
        return false;
    }
    /// MissileStorageMax: Total missile storage capacity across all types.
    if (variable_name == "MissileStorageMax")
    {
        if (auto tubes = ship.getComponent<MissileTubes>())
        {
            int total_max = 0;
            for (int amount : tubes->storage_max)
                if (amount > 0) total_max += amount;
            value = static_cast<float>(total_max);
            return true;
        }
        return false;
    }
    /// MissileStorageFraction: Stored missiles as a fraction of total missile
    /// storage capacity, from 0.0 to 1.0. Returns 0.0 if total capacity is 0.
    if (variable_name == "MissileStorageFraction")
    {
        if (auto tubes = ship.getComponent<MissileTubes>())
        {
            int total = 0;
            int total_max = 0;
            for (int amount : tubes->storage)
                if (amount > 0) total += amount;
            for (int amount : tubes->storage_max)
                if (amount > 0) total_max += amount;
            value = total_max > 0 ? static_cast<float>(total) / static_cast<float>(total_max) : 0.0f;
            return true;
        }
        return false;
    }

    for (int n = 0; n < ShipSystem::COUNT; n++)
    {
        auto c = ShipSystem::get(ship, static_cast<ShipSystem::Type>(n));
        /// <shipsystem>Health (reactorHealth, etc.): The ShipSystem's health
        /// value, from -1.0 to 1.0, where 1.0 is undamaged and 0.0 is broken.
        SHIP_VARIABLE2(getSystemName(ShipSystem::Type(n)).replace(" ", "") + "Health", c->health);
        /// <shipsystem>Power (reactorPower, etc.): The ShipSystem's power level
        /// divided by 3, from 0.0 to 1.0. A 100% power level is returned as 0.33,
        /// 200% as 0.67, and 300% as 1.0.
        SHIP_VARIABLE2(getSystemName(ShipSystem::Type(n)).replace(" ", "") + "Power", c->power_level / 3.0f);
        /// <shipsystem>Heat (reactorHeat, etc.): The ShipSystem's heat level,
        /// from 0.0 to 1.0. Systems take overheat damage at 1.0.
        SHIP_VARIABLE2(getSystemName(ShipSystem::Type(n)).replace(" ", "") + "Heat", c->heat_level);
        /// <shipsystem>Coolant (reactorCoolant, etc.): The ShipSystem's coolant
        /// level, from 0.0 to 10.0.
        SHIP_VARIABLE2(getSystemName(ShipSystem::Type(n)).replace(" ", "") + "Coolant", c->coolant_level);
        /// <shipsystem>Hacked (reactorHacked, etc.): The ShipSystem's hacked
        /// level, from 0.0 to 1.0.
        SHIP_VARIABLE2(getSystemName(ShipSystem::Type(n)).replace(" ", "") + "Hacked", c->hacked_level);
        /// <shipsystem>Effectiveness (reactorEffectiveness, etc.): The
        /// ShipSystem's current effectiveness, where 1.0 is baseline and
        /// overpowering can raise it up to 3.0. Reduced by damage, heat, and
        /// hacking.
        SHIP_VARIABLE2(getSystemName(ShipSystem::Type(n)).replace(" ", "") + "Effectiveness", c->getSystemEffectiveness());
        /// <shipsystem>Disabled (reactorDisabled, etc.): Returns 1.0 if the
        /// ShipSystem's health is 0.0 or lower, otherwise 0.0.
        SHIP_VARIABLE2(getSystemName(ShipSystem::Type(n)).replace(" ", "") + "Disabled", c->health <= 0.0f ? 1.0f : 0.0f);
        /// <shipsystem>Overheating (reactorOverheating, etc.): Returns 1.0 if the
        /// ShipSystem's heat level is at 1.0 or higher, otherwise 0.0.
        SHIP_VARIABLE2(getSystemName(ShipSystem::Type(n)).replace(" ", "") + "Overheating", c->heat_level >= 1.0f ? 1.0f : 0.0f);
        /// <shipsystem>PowerRequest (reactorPowerRequest, etc.): The
        /// ShipSystem's requested power level divided by 3, from 0.0 to 1.0.
        SHIP_VARIABLE2(getSystemName(ShipSystem::Type(n)).replace(" ", "") + "PowerRequest", c->power_request / 3.0f);
        /// <shipsystem>CoolantRequest (reactorCoolantRequest, etc.): The
        /// ShipSystem's requested coolant level divided by 10, from 0.0 to 1.0.
        SHIP_VARIABLE2(getSystemName(ShipSystem::Type(n)).replace(" ", "") + "CoolantRequest", c->coolant_request / Coolant::max_per_system);
        /// <shipsystem>AutoRepair (reactorAutoRepair, etc.): Returns 1.0 if the
        /// ShipSystem has automatic repair active, otherwise 0.0.
        SHIP_VARIABLE2(getSystemName(ShipSystem::Type(n)).replace(" ", "") + "AutoRepair", c->auto_repair_per_second > 0.0f ? 1.0f : 0.0f);
    }

    LOG(Warning, "[hardware] Unknown variable: ", variable_name);
    value = 0.0f;
    return false;
}
