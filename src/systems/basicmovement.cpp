#include "basicmovement.h"
#include "components/spin.h"
#include "components/orbit.h"
#include "components/collision.h"
#include "components/moveto.h"
#include "ecs/query.h"
#include "vectorUtils.h"
#include "menus/luaConsole.h"
#include "multiplayer_client.h"
#include "multiplayer_server.h"


void BasicMovementSystem::update(float delta)
{
    if (delta <= 0.0f) return;

    // Clients predict spin and orbit movement locally in InterpolationSystem
    // from replicated data instead of replicating Transforms every frame.
    if (!game_client || !game_client.isAlive())
    {
        for (auto [entity, spin, transform] : sp::ecs::Query<Spin, sp::Transform>())
        {
            auto rotation = transform.getRotation();
            if (!spin.server_initialized)
            {
                spin.server_initialized = true;
                spin.sync_rotation = rotation;
                spin.sync_revision++;
            }
            else if (std::abs(angleDifference(rotation, spin.server_rotation)) > 1.0f)
            {
                // The entity was rotated outside of spin movement; replicate
                // its rotation so clients can resynchronize their prediction.
                spin.sync_rotation = rotation;
                spin.sync_revision++;
            }

            spin.server_rotation = rotation + delta * spin.rate;
            transform.setRotationNoReplication(spin.server_rotation);
        }

        for (auto [entity, orbit, transform] : sp::ecs::Query<Orbit, sp::Transform>())
        {
            if (auto tt = orbit.target.getComponent<sp::Transform>())
                orbit.center = tt->getPosition();

            auto position = transform.getPosition();
            if (!orbit.server_initialized)
            {
                orbit.server_initialized = true;
                orbit.sync_position = position;
                orbit.sync_revision++;
            }
            else if (glm::length2(position - orbit.server_position) > 1.0f)
            {
                // The entity was moved outside of orbit movement; replicate
                // its position so clients can resynchronize their prediction.
                orbit.sync_position = position;
                orbit.sync_revision++;
            }

            float angle = vec2ToAngle(position - orbit.center);
            if (orbit.time != 0) angle += delta / orbit.time * 360.0f;

            orbit.server_position = orbit.center + vec2FromAngle(angle) * orbit.distance;
            transform.setPositionNoReplication(orbit.server_position);
        }
    }

    for(auto [entity, moveto, transform] : sp::ecs::Query<MoveTo, sp::Transform>()) {
        auto diff = moveto.target - transform.getPosition();
        float movement = delta * moveto.speed;
        float distance = glm::length2(diff);

        if (distance > 100.0f * 100.0f)
        {
            auto v = glm::normalize(diff);
            transform.setRotationNoReplication(vec2ToAngle(v));
            if (distance < movement * movement)
                movement = std::sqrt(distance);
            transform.setPositionNoReplication(transform.getPosition() + v * movement);
        }
        else if (game_server.isAlive())
        {
            if (moveto.on_arrival)
                LuaConsole::checkResult(moveto.on_arrival.call<void>(entity, transform.getPosition().x, transform.getPosition().y));
            entity.removeComponent<MoveTo>();
        }
    }
}
