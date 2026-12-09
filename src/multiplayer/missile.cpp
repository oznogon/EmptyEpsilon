#include "multiplayer/missile.h"
#include "multiplayer.h"


BASIC_REPLICATION_IMPL(MissileFlightReplication, MissileFlight)
    BASIC_REPLICATION_FIELD(speed);
}

BASIC_REPLICATION_IMPL(MissileHomingReplication, MissileHoming)
    BASIC_REPLICATION_FIELD(turn_rate);
    BASIC_REPLICATION_FIELD(range);
    BASIC_REPLICATION_FIELD(target);
    BASIC_REPLICATION_FIELD(target_angle);
}
