#include "interpolation.h"
#include "components/collision.h"
#include "components/moveto.h"
#include "components/orbit.h"
#include "components/spin.h"
#include "ecs/query.h"
#include "engine.h"
#include "multiplayer_client.h"
#include "vectorUtils.h"

void InterpolationSystem::update(float delta)
{
    // Interpolation is client-side only.
    if (!game_client || !game_client.isAlive()) return;

    float sample_time = engine->getElapsedTime() - interpolation_delay;
    for (auto [entity, transform, physics, moveto] : sp::ecs::Query<sp::Transform, sp::ecs::optional<sp::Physics>, sp::ecs::optional<MoveTo>>())
    {
        if (!physics && !moveto) continue;
        // Predict Orbit position and Spin rotation locally instead
        // interpolating from replicated Transform snapshots.
        bool predict_position = entity.hasComponent<Orbit>();
        bool predict_rotation = entity.hasComponent<Spin>();
        if (predict_position && predict_rotation) continue;

        glm::vec2 position;
        float rotation;
        if (transform.getInterpolatedTransform(sample_time, position, rotation))
        {
            if (!predict_position) transform.setPositionNoReplication(position);
            if (!predict_rotation) transform.setRotationNoReplication(rotation);
        }
    }

    // Can predict Orbit position from replicated Orbit data and target
    // Transforms, so predict it locally instead of relying on potentially laggy
    // replicated positions.
    struct OrbitEntity
    {
        Orbit* orbit;
        sp::Transform* transform;
        int depth;
    };
    std::vector<OrbitEntity> orbit_entities;

    for (auto [entity, orbit, transform] : sp::ecs::Query<Orbit, sp::Transform>())
    {
        int depth = 0;
        auto parent = orbit.target;

        for (int i = 0; i < 32 && parent && parent.hasComponent<Orbit>(); i++)
        {
            depth++;
            parent = parent.getComponent<Orbit>()->target;
        }
        orbit_entities.push_back({&orbit, &transform, depth});
    }
    std::sort(orbit_entities.begin(), orbit_entities.end(),
        [](const OrbitEntity& a, const OrbitEntity& b)
        { return a.depth < b.depth; }
    );

    for (auto& entry : orbit_entities)
    {
        auto& orbit = *entry.orbit;
        auto& transform = *entry.transform;
        glm::vec2 center = orbit.center;

        if (auto target_transform = orbit.target.getComponent<sp::Transform>())
            center = target_transform->getPosition();

        orbit.center = center;

        if (!orbit.client_initialized)
        {
            orbit.client_position = transform.getPosition();
            orbit.client_sync_revision = orbit.sync_revision;
            orbit.client_initialized = true;
        }
        else if (orbit.sync_revision != orbit.client_sync_revision)
        {
            orbit.client_sync_revision = orbit.sync_revision;
            orbit.client_position = orbit.sync_position;
        }

        float angle = vec2ToAngle(orbit.client_position - center);
        if (orbit.time != 0.0f && delta > 0.0f)
            angle += delta / orbit.time * 360.0f;

        orbit.client_position = center + vec2FromAngle(angle) * orbit.distance;
        transform.setPositionNoReplication(orbit.client_position);
    }

    // Can predict Spin from the replicated rotation rate, so predict it locally
    // instead of relying on potentially laggy replicated rotations.
    for (auto [entity, spin, transform] : sp::ecs::Query<Spin, sp::Transform>())
    {
        if (!spin.client_initialized)
        {
            spin.client_rotation = transform.getRotation();
            spin.client_sync_revision = spin.sync_revision;
            spin.client_initialized = true;
        }
        else if (spin.sync_revision != spin.client_sync_revision)
        {
            spin.client_sync_revision = spin.sync_revision;
            spin.client_rotation = spin.sync_rotation;
        }

        if (delta > 0.0f) spin.client_rotation += delta * spin.rate;

        transform.setRotationNoReplication(spin.client_rotation);
    }
}
