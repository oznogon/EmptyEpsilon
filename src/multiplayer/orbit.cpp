#include "multiplayer/orbit.h"
#include "multiplayer.h"
#include "components/collision.h"


BASIC_REPLICATION_IMPL(OrbitReplication, Orbit)
    BASIC_REPLICATION_FIELD(target);
    {
        // When the orbit target entity has a Transform, BasicMovementSystem
        // derives center from it every tick on both server and client, so
        // replicating center then is a wasted 60 Hz stream (and clients
        // overwrite it locally anyway). Only replicate center for
        // fixed-point orbits, where it is the actual orbit origin.
        const bool derive_from_target = target.target && target.target.getComponent<sp::Transform>();
        switch(BRR) {
        case BasicReplicationRequest::SendAll: if (!derive_from_target) { flags |= flag; tmp << target.center; } break;
        case BasicReplicationRequest::Update: if (!derive_from_target && target.center != backup->center) { flags |= flag; tmp << target.center; backup->center = target.center; } break;
        case BasicReplicationRequest::Receive: if (flags & flag) packet >> target.center; break;
        }
        flag <<= 1;
    }
    BASIC_REPLICATION_FIELD(distance);
    BASIC_REPLICATION_FIELD(time);
}
