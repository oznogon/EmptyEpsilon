#pragma once

#include "ecs/entity.h"

// Component to orbit around another object or a fixed point
class Orbit
{
public:
    sp::ecs::Entity target;
    glm::vec2 center;
    float distance = 1000.0f;
    float time = 60.0f;

    // Replicate authoritative position only when the server moves the entity
    // outside of Orbit movement.
    glm::vec2 sync_position{};
    uint32_t sync_revision = 0;

    // Local simulation state, not replicated.
    bool server_initialized = false;
    glm::vec2 server_position{};
    bool client_initialized = false;
    glm::vec2 client_position{};
    uint32_t client_sync_revision = 0;
};
