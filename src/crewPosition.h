#pragma once

#include <optional>
#include <stdint.h>
#include <io/dataBuffer.h>


enum class CrewPosition
{
    // 6/5-player crew
    helmsOfficer,
    weaponsOfficer,
    engineering,
    scienceOfficer,
    relayOfficer,
    // 4/3-player crew
    tacticalOfficer,     // helms + weapons - shields
    engineeringPlus, // engineering + shields
    operationsOfficer,   // science + comms
    // 1-player crew
    singlePilot,
    // Split weapon screens
    beamWeaponsOfficer,
    missileWeaponsOfficer,
    // Extra screens
    damageControl,
    powerManagement,
    databaseView,
    dockingBay,
    strategicMap,
    commsOnly,
    shipLog,
    radarOfficer,
    probeCamera,
    targetAnalysis,
    briefing,
    droneOperations,
    blinkenlights,

    MAX
};

string crewPositionToString(CrewPosition value);
std::optional<CrewPosition> tryParseCrewPosition(string value);

// Limit MAX crew positions to 32-bit limit (30).
static_assert(static_cast<int>(CrewPosition::MAX) < 31);
class CrewPositions
{
public:
    void add(CrewPosition cp) { mask |= 1ULL << static_cast<int>(cp); }
    void remove(CrewPosition cp) { mask &= ~(1ULL << static_cast<int>(cp)); }
    bool has(CrewPosition cp) const { return mask & (1ULL << static_cast<int>(cp)); }

    uint64_t mask = 0;

    bool operator==(const CrewPositions& other) { return mask == other.mask; }
    bool operator!=(const CrewPositions& other) { return mask != other.mask; }

    class Iterator {
    public:
        Iterator(uint64_t _mask, CrewPosition _cp) : mask(_mask), cp(_cp) {
            if(cp != CrewPosition::MAX && (mask & (1ULL << int(cp))) == 0) {
                ++(*this);
            }
        }
        bool operator!=(const Iterator& other) const { return cp != other.cp; }
        void operator++() {
            cp = CrewPosition(int(cp)+1);
            while(cp != CrewPosition::MAX && (mask & (1ULL << int(cp))) == 0) {
                cp = CrewPosition(int(cp)+1);
            }
        }
        CrewPosition operator*() { return cp; }
    private:
        uint64_t mask;
        CrewPosition cp;
    };
    Iterator begin() { return {mask, CrewPosition(0)}; }
    Iterator end() { return {mask, CrewPosition::MAX}; }

    static CrewPositions all() { return CrewPositions{(1 << int(CrewPosition::MAX)) - 1}; }
};

namespace sp::io {
    static inline DataBuffer& operator << (DataBuffer& packet, const CrewPositions& cps) { packet << cps.mask; return packet;}
    static inline DataBuffer& operator >> (DataBuffer& packet, CrewPositions& cps) { packet >> cps.mask; return packet; }
}
