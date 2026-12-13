#include "interpolation.h"
#include "components/collision.h"
#include "components/moveto.h"
#include "components/orbit.h"
#include "ecs/query.h"
#include "engine.h"
#include "multiplayer_client.h"


void InterpolationSystem::update(float /*delta*/)
{
    // Interpolation is a client-side only.
    if (!game_client || !game_client.isAlive()) return;

    float sample_time = engine->getElapsedTime() - interpolation_delay;
    for (auto [entity, transform, physics, moveto, orbit] : sp::ecs::Query<sp::Transform, sp::ecs::optional<sp::Physics>, sp::ecs::optional<MoveTo>, sp::ecs::optional<Orbit>>())
    {
        if (!physics && !moveto && !orbit) continue;

        glm::vec2 position;
        float rotation;
        if (transform.getInterpolatedTransform(sample_time, position, rotation))
        {
            transform.setPositionNoReplication(position);
            transform.setRotationNoReplication(rotation);
        }
    }
}
