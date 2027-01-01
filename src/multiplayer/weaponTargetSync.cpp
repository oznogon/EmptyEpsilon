#include "weaponTargetSync.h"
#include "playerInfo.h"

#include "components/beamWeaponTarget.h"
#include "components/missileWeaponTarget.h"
#include "components/target.h"

uint32_t WeaponTargetSync::beginRequest(uint8_t channels)
{
    next_sequence++;
    if (next_sequence == 0) next_sequence = 1;

    pending_sequence = next_sequence;
    pending_channels = channels;

    return pending_sequence;
}

WeaponTargetSync::State WeaponTargetSync::readState(Priority priority) const
{
    State state;
    auto generic = my_spaceship.getComponent<Target>();
    auto beam = my_spaceship.getComponent<BeamWeaponTarget>();
    auto missile = my_spaceship.getComponent<MissileWeaponTarget>();

    if (generic) state.revisions[0] = generic->revision;
    if (beam) state.revisions[1] = beam->revision;
    if (missile) state.revisions[2] = missile->revision;

    switch (priority)
    {
    case Priority::BeamThenMissileThenGeneric:
        if (beam) state.target = beam->entity;
        else if (missile) state.target = missile->entity;
        else if (generic) state.target = generic->entity;
        break;
    case Priority::BeamThenGeneric:
        if (beam) state.target = beam->entity;
        else if (generic) state.target = generic->entity;
        break;
    case Priority::MissileThenGeneric:
        if (missile) state.target = missile->entity;
        else if (generic) state.target = generic->entity;
        break;
    case Priority::GenericThenBeamThenMissile:
        if (generic) state.target = generic->entity;
        else if (beam) state.target = beam->entity;
        else if (missile) state.target = missile->entity;
        break;
    }
    return state;
}

bool WeaponTargetSync::update(Priority priority, sp::ecs::Entity current, sp::ecs::Entity& authoritative)
{
    auto state = readState(priority);

    if (pending_sequence != 0)
    {
        if (!my_player_info) return false;

        uint32_t ack_sequences[3] = {
            my_player_info->target_ack_sequence,
            my_player_info->beam_target_ack_sequence,
            my_player_info->missile_target_ack_sequence
        };
        uint32_t ack_revisions[3] = {
            my_player_info->target_ack_revision,
            my_player_info->beam_target_ack_revision,
            my_player_info->missile_target_ack_revision
        };

        for (int n = 0; n < 3; n++)
        {
            if (!(pending_channels & (1 << n))) continue;
            if (static_cast<int32_t>(ack_sequences[n] - pending_sequence) < 0)
                return false;
            if (static_cast<int32_t>(state.revisions[n] - ack_revisions[n]) < 0)
                return false;
        }

        pending_sequence = 0;
        pending_channels = 0;
        for (int n = 0; n < 3; n++) last_revisions[n] = state.revisions[n];

        authoritative = state.target;
        return authoritative != current;
    }

    bool changed = false;
    for (int n = 0; n < 3; n++)
    {
        if (last_revisions[n] != state.revisions[n]) changed = true;
        last_revisions[n] = state.revisions[n];
    }

    if (changed || state.target != current)
    {
        authoritative = state.target;
        return true;
    }

    return false;
}
