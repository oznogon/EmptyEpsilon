#pragma once

#include <stdint.h>

// Component to spin around your axis all the time.
class Spin
{
public:
    float rate = 0.0f;

    // Replicate authoritative position only when the server rotates the entity
    // outside of Spin rotation.
    float sync_rotation = 0.0f;
    uint32_t sync_revision = 0;

    // Local simulation state, not replicated.
    bool server_initialized = false;
    float server_rotation = 0.0f;
    bool client_initialized = false;
    float client_rotation = 0.0f;
    uint32_t client_sync_revision = 0;
};
