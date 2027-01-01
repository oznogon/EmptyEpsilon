#pragma once

#include "ecs/entity.h"

// Handle local weapons targeting and synchronize it with the server.
class WeaponTargetSync
{
public:
    enum Channel : uint8_t
    {
        Generic = 1 << 0,
        Beam = 1 << 1,
        Missile = 1 << 2,
        All = Generic | Beam | Missile
    };

    // Define priority states for different targeting methods.
    enum class Priority
    {
        BeamThenMissileThenGeneric,
        BeamThenGeneric,
        MissileThenGeneric,
        GenericThenBeamThenMissile
    };

    // Start a new target request for the given channels and return its
    // sequence.
    uint32_t beginRequest(uint8_t channels);
    // Reconcile local selection with the server and optionally adopt its
    // target.
    bool update(Priority priority, sp::ecs::Entity current, sp::ecs::Entity& authoritative);

private:
    struct State
    {
        sp::ecs::Entity target;
        uint32_t revisions[3] = {0, 0, 0};
    };

    uint32_t next_sequence = 0;
    uint32_t pending_sequence = 0;
    uint8_t pending_channels = 0;
    uint32_t last_revisions[3] = {0, 0, 0};

    // Read the current replicated targets and their revisions.
    State readState(Priority priority) const;
};
