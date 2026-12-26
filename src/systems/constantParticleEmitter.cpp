#include "systems/constantParticleEmitter.h"

#include <algorithm>

#include "components/collision.h"
#include "components/constantParticleEmitter.h"
#include "ecs/query.h"
#include "particleEffect.h"
#include "random.h"

void ConstantParticleEmitterSystem::update(float delta)
{
    for (auto [entity, emitter, transform] : sp::ecs::Query<ConstantParticleEmitter, sp::Transform>())
    {
        emitter.delay -= delta;
        if (emitter.delay <= 0.0f)
        {
            emitter.delay = emitter.interval;
            auto pos = glm::vec3(transform.getPosition().x, transform.getPosition().y, 0);
            ParticleEngine::spawn(
                pos,
                pos + glm::vec3(
                    random(-emitter.travel_random_range, emitter.travel_random_range),
                    random(-emitter.travel_random_range, emitter.travel_random_range),
                    random(-emitter.travel_random_range, emitter.travel_random_range)
                ),
                emitter.start_color,
                emitter.end_color,
                emitter.start_size,
                emitter.end_size,
                emitter.life_time,
                emitter.face_camera
            );
        }
    }
}
