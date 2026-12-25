#include "multiplayer/spin.h"
#include "multiplayer.h"


BASIC_REPLICATION_IMPL(SpinReplication, Spin)
    BASIC_REPLICATION_FIELD(rate);
    BASIC_REPLICATION_FIELD(sync_rotation);
    BASIC_REPLICATION_FIELD(sync_revision);
}
