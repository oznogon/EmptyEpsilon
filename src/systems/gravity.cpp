#include "systems/gravity.h"
#include "components/gravity.h"
#include "components/collision.h"
#include "components/hull.h"
#include "systems/collision.h"
#include "systems/damage.h"
#include "multiplayer_server.h"
#include "ecs/query.h"
#include "menus/luaConsole.h"
#include <glm/gtx/norm.hpp>

void GravitySystem::update(float delta)
{
    static constexpr float max_force = 10000.0f;
    if (delta <= 0.0f) return;

    for (auto [source, grav, source_transform] : sp::ecs::Query<Gravity, sp::Transform>())
    {
        for (auto target : sp::CollisionSystem::queryArea(source_transform.getPosition() - glm::vec2(grav.range, grav.range), source_transform.getPosition() + glm::vec2(grav.range, grav.range)))
        {
            if (target == source) continue;

            auto tt = target.getComponent<sp::Transform>();
            if (!tt) continue;

            auto diff = source_transform.getPosition() - tt->getPosition();
            float dist2 = std::max(1.0f, glm::length2(diff));
            if (dist2 > grav.range * grav.range) continue;

            float force = std::min(max_force, (grav.range * grav.range * grav.force) / dist2);

            glm::vec2 direction = diff / std::sqrt(dist2);
            if (grav.spiral)
            {
                // Strong tangential pull into orbit and weak inward pull.
                glm::vec2 tangent(-direction.y, direction.x);
                tt->setPosition(tt->getPosition() + (tangent + direction * 0.2f) * (delta * force));
            }
            else
            {
                tt->setPosition(tt->getPosition() + direction * (delta * force));
            }

            if (game_server.isAlive())
            {
                // Trigger at the center of the gravity well. The callback can
                // teleport, destroy, or otherwise modify the target, so stop
                // processing if either entity is gone.
                if (force >= max_force && grav.on_singularity)
                {
                    LuaConsole::checkResult(grav.on_singularity.call<void>(source, target));
                    if (!source) break;
                    if (!target) continue;
                }

                // Deal damage while pulling entities toward center
                if (grav.damage && force > 100.0f)
                {
                    const DamageInfo info({}, DamageType::Kinetic, source_transform.getPosition());
                    DamageSystem::applyDamage(target, force * delta / 10.0f, info);
                }
            }
        }
    }
}

void GravitySystem::renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity e, glm::vec2 screen_position, float scale, float rotation, Gravity& component)
{
    renderer.drawCircleOutline(screen_position, component.range * scale, 2.0, glm::u8vec4(255, 255, 255, 32));
}
