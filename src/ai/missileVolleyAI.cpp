#include "components/ai.h"
#include "components/missiletubes.h"
#include "components/mounts.h"
#include "components/maneuveringthrusters.h"
#include "components/collision.h"
#include "systems/missilesystem.h"
#include "ai/missileVolleyAI.h"
#include "ai/aiFactory.h"

REGISTER_SHIP_AI(MissileVolleyAI, "missilevolley");

MissileVolleyAI::MissileVolleyAI(sp::ecs::Entity owner)
: ShipAI(owner)
{
    flank_position = Unknown;
}

bool MissileVolleyAI::canSwitchAI()
{
    return true;
}

void MissileVolleyAI::runLight(float delta)
{
    ShipAI::runLight(delta);
}

void MissileVolleyAI::runHeavy(float delta)
{
    ShipAI::runHeavy(delta);
}

void MissileVolleyAI::runOrders()
{
    flank_position = Unknown;
    ShipAI::runOrders();
}

void MissileVolleyAI::runAttack(sp::ecs::Entity target)
{
    // If we don't have missiles, just attack normally.
    if (!has_missiles)
    {
        ShipAI::runAttack(target);
        return;
    }

    // If we don't have tubes, just attack normally.
    auto tubes = owner.getComponent<MissileTubes>();
    if (!tubes)
    {
        ShipAI::runAttack(target);
        return;
    }

    // Don't run the broadside volley AI if our HVLI tubes face fore/aft only.
    if (MissileWeaponDataRegistry::instance().getTurnrate(best_missile_type) == 0.0f
        && (weapon_direction == EWeaponDirection::Front || weapon_direction == EWeaponDirection::Rear))
    {
        ShipAI::runAttack(target);
        return;
    }

    // If we don't exist (or are internally docked), really don't bother.
    auto transform = owner.getComponent<sp::Transform>();
    if (!transform) return;

    // If our target doesn't exist, don't bother.
    auto target_transform = target.getComponent<sp::Transform>();
    if (!target_transform) return;

    auto position_diff = target_transform->getPosition() - transform->getPosition();
    float target_angle = vec2ToAngle(position_diff);
    float distance = glm::length(position_diff);

    if (flank_position == Unknown)
    {
        // No flanking position. Do we want to go left or right of the target?
        auto left_point = target_transform->getPosition() + vec2FromAngle(target_angle - 120) * 3500.0f;
        auto right_point = target_transform->getPosition() + vec2FromAngle(target_angle + 120) * 3500.0f;
        if (angleDifference(
                vec2ToAngle(left_point - transform->getPosition()),
                transform->getRotation()
            ) < angleDifference(
                vec2ToAngle(right_point - transform->getPosition()),
                transform->getRotation()
            ))
            flank_position = Left;
        else
            flank_position = Right;
    }

    if (distance < 4500.0f)
    {
        auto mounts = owner.getComponent<Mounts>();
        bool all_possible_loaded = true;

        if (mounts)
        {
            for (auto& tube : mounts->mounts)
            {
                if (tube.type != MountType::MissileWeapon) continue;
                // Base AI already loads the tubes with available missiles.
                // If a tube is being loaded with a new missile, then we still
                // have missiles to load before we want to fire.
                if (tube.state == MountState::Loading)
                {
                    all_possible_loaded = false;
                    break;
                }
            }
        }

        if (all_possible_loaded)
        {
            int can_fire_count = 0;
            // Count eligible mounts.
            if (mounts)
            {
                for (auto& tube : mounts->mounts)
                {
                    if (tube.type != MountType::MissileWeapon) continue;
                    if (tube.state != MountState::Loaded) continue;

                    const float target_angle = calculateFiringSolution(target, tube);

                    // If we aren't getting an invalid angle, we can shoot.
                    if (target_angle != std::numeric_limits<float>::infinity())
                        can_fire_count++;
                }
            }

            // Shoot eligible mounts with a 40-degree spread.
            if (mounts)
            {
                for (auto& tube : mounts->mounts)
                {
                    if (tube.type != MountType::MissileWeapon) continue;
                    if (tube.state != MountState::Loaded) continue;

                    const float target_angle = calculateFiringSolution(target, tube);

                    if (target_angle != std::numeric_limits<float>::infinity())
                    {
                        if (!canFireMissile(tube, *mounts)) continue;
                        can_fire_count--;

                        if (MissileWeaponDataRegistry::instance().getTurnrate(tube.type_loaded) == 0.0f || can_fire_count == 0)
                            MissileSystem::fire(owner, tube, target_angle, target);
                        else if ((can_fire_count % 2) == 0)
                            MissileSystem::fire(owner, tube, target_angle + 20.0f * (static_cast<float>(can_fire_count) * 0.5f), target);
                        else
                            MissileSystem::fire(owner, tube, target_angle - 20.0f * static_cast<float>(can_fire_count + 1) * 0.5f, target);
                    }
                }
            }
        }
    }

    glm::vec2 target_position{};
    const float flank_angle = flank_position == Left ? -120 : 120;
    target_position = target_transform->getPosition() + vec2FromAngle(target_angle + flank_angle) * 3500.0f;

    // Stay put if standing ground, move otherwise.
    auto ai = owner.getComponent<AIController>();
    if (ai && ai->orders == AIOrder::StandGround)
    {
        if (auto thrusters = owner.getComponent<ManeuveringThrusters>())
            thrusters->target = vec2ToAngle(target_position - transform->getPosition());
    }
    else flyTowards(target_position, 0.0f);
}
