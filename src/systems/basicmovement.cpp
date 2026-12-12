#include "basicmovement.h"
#include "components/spin.h"
#include "components/orbit.h"
#include "components/collision.h"
#include "components/moveto.h"
#include "ecs/query.h"
#include "vectorUtils.h"
#include "menus/luaConsole.h"
#include "multiplayer_server.h"


void BasicMovementSystem::update(float delta)
{
    if (delta <= 0.0f) return;

    for(auto [entity, spin, transform] : sp::ecs::Query<Spin, sp::Transform>()) {
        transform.setRotationNoReplication(transform.getRotation() + delta * spin.rate);
    }

    for(auto [entity, orbit, transform] : sp::ecs::Query<Orbit, sp::Transform>()) {
        if (auto tt = orbit.target.getComponent<sp::Transform>())
            orbit.center = tt->getPosition();

        float angle = static_cast<float>(vec2ToAngle(transform.getPosition() - orbit.center));
        if (orbit.time != 0)
            angle += delta / orbit.time * 360.0f;
        transform.setPositionNoReplication(orbit.center + toDVec2(vec2FromAngle(angle) * orbit.distance));
    }

    for(auto [entity, moveto, transform] : sp::ecs::Query<MoveTo, sp::Transform>()) {
        auto diff = moveto.target - transform.getPosition();
        float movement = delta * moveto.speed;
        double distance = glm::length2(diff);

        if (distance > 100.0 * 100.0)
        {
            auto v = glm::normalize(diff);
            transform.setRotationNoReplication(static_cast<float>(vec2ToAngle(v)));
            if (distance < static_cast<double>(movement) * movement)
                movement = static_cast<float>(std::sqrt(distance));
            transform.setPositionNoReplication(transform.getPosition() + v * static_cast<double>(movement));
        }
        else if (game_server.isAlive())
        {
            if (moveto.on_arrival)
                LuaConsole::checkResult(moveto.on_arrival.call<void>(entity, transform.getPosition().x, transform.getPosition().y));
            entity.removeComponent<MoveTo>();
        }
    }
}
