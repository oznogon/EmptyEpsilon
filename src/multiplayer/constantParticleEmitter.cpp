#include "multiplayer/constantParticleEmitter.h"
#include "multiplayer.h"


BASIC_REPLICATION_IMPL(ConstantParticleEmitterReplication, ConstantParticleEmitter)
    BASIC_REPLICATION_FIELD(interval);
    BASIC_REPLICATION_FIELD(travel_random_range);
    BASIC_REPLICATION_FIELD(start_color);
    BASIC_REPLICATION_FIELD(end_color);
    BASIC_REPLICATION_FIELD(start_size);
    BASIC_REPLICATION_FIELD(end_size);
    BASIC_REPLICATION_FIELD(life_time);
    BASIC_REPLICATION_FIELD(face_camera);
}
