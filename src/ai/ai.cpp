#include "ai/ai.h"
#include "ai/aiFactory.h"
#include "ecs/query.h"

#include "components/ai.h"
#include "components/beamweapon.h"
#include "components/collision.h"
#include "components/docking.h"
#include "components/drone.h"
#include "components/faction.h"
#include "components/hull.h"
#include "components/impulse.h"
#include "components/jumpdrive.h"
#include "components/maneuveringthrusters.h"
#include "components/missiletubes.h"
#include "components/mounts.h"
#include "components/moveto.h"
#include "components/radar.h"
#include "components/target.h"
#include "components/warpdrive.h"

#include "systems/collision.h"
#include "systems/docking.h"
#include "systems/jumpsystem.h"
#include "systems/missilesystem.h"
#include "systems/radarblock.h"
#include "systems/warpsystem.h"

REGISTER_SHIP_AI(ShipAI, "default");

// The AI treats an entity's largest physical dimension as its radius. This
// matches how pathfinding sizes avoidance obstacles, so approach distances stay
// consistent with the space an entity actually occupies.
static float getEntityRadius(sp::ecs::Entity entity)
{
    if (auto physics = entity.getComponent<sp::Physics>())
        return physics->getLargestDimension();
    return 0.0f;
}

ShipAI::ShipAI(sp::ecs::Entity owner)
: owner(owner)
{
}

bool ShipAI::canSwitchAI()
{
    return true;
}

void ShipAI::drawOnGMRadar(sp::RenderTarget& renderer, glm::vec2 draw_position, float scale)
{
    auto transform = owner.getComponent<sp::Transform>();
    if (!transform) return;

    auto world_position = transform->getPosition();
    if (auto target = owner.getComponent<Target>())
    {
        if (auto t = target->entity.getComponent<sp::Transform>())
        {
            auto v = t->getPosition() - world_position;
            renderer.drawLine(draw_position, draw_position + v * scale, 1.0f, glm::u8vec4(255, 128, 128, 64));
        }
    }

    auto p0 = draw_position;
    for (unsigned int n = 0; n < pathPlanner.route.size(); n++)
    {
        auto p1 = draw_position + (pathPlanner.route[n] - world_position) * scale;
        renderer.drawLine(p0, p1, 1.0f, glm::u8vec4(255, 255, 255, 64));
        p0 = p1;
    }
}

void ShipAI::run(float delta)
{
    runLight(delta);
    runHeavy(delta);
}

void ShipAI::runLight(float delta)
{
    // Collect any completed async pathfinding results.
    pathPlanner.tryCollectResult();

    // Defer A* re-planning to runHeavy, which re-enables this flag.
    m_allow_path_planning = false;

    if (auto thrusters = owner.getComponent<ManeuveringThrusters>())
        thrusters->stop();

    if (auto impulse = owner.getComponent<ImpulseEngine>())
        impulse->request = 0.0f;

    if (auto warp = owner.getComponent<WarpDrive>()) warp->request = 0;

    // Update ranges before calculating.
    if (auto lrr = owner.getComponent<LongRangeRadar>())
    {
        short_range = lrr->short_range;
        long_range = lrr->long_range;

        if (auto sensors = owner.getComponent<SensorsSystem>())
        {
            float eff = sensors->getSystemEffectiveness();
            short_range = sensorsScaleShortRange(short_range, eff);
            long_range = sensorsScaleLongRange(long_range, eff);
        }

        relay_range = long_range * 2.0f;
    }

    if (pathfind_cooldown > 0.0f) pathfind_cooldown -= delta;
    if (missile_fire_delay > 0.0f) missile_fire_delay -= delta;
    if (update_target_delay > 0.0f) update_target_delay -= delta;

    // Stagger pathfinding when many ships simultaneously lose their target.
    bool has_target = owner.hasComponent<Target>();
    if (!has_target && had_target_last_frame)
        pathfind_cooldown = random(0.0f, 1.0f);
    had_target_last_frame = has_target;

    if (!has_target) unguided_side_offset = 0.0f;

    // Execute movement from the existing cached route. Skipped while holding
    // broadside unguided aim.
    if (unguided_side_offset == 0.0f && pathPlanner.route.size() > 0)
    {
        auto docking_port = owner.getComponent<DockingPort>();
        auto ai = owner.getComponent<AIController>();

        // We're moving, so abort any dock unless the AI itself ordered
        // docking and the approach is already underway. Allow the
        // DockingSystem to control both the approach and docked state.
        bool docking_in_progress = (
            docking_port
            && (
                docking_port->state == DockingPort::State::Docking
                || docking_port->state == DockingPort::State::Docked
            ) && ai
            && ai->orders == AIOrder::Dock
        );

        if (docking_port && !docking_in_progress)
        {
            if (docking_port->state == DockingPort::State::Docked)
                DockingSystem::requestUndock(owner);
            else if (docking_port->state == DockingPort::State::Docking)
                DockingSystem::abortDock(owner);
        }

        auto ot = owner.getComponent<sp::Transform>();
        if (ot && !docking_in_progress)
        {
            auto diff = pathPlanner.route[0] - ot->getPosition();
            float distance = glm::length(diff);
            auto target_rotation = vec2ToAngle(diff);
            float rotation_diff = fabs(angleDifference(target_rotation, ot->getRotation()));

            if (auto thrusters = owner.getComponent<ManeuveringThrusters>())
                thrusters->target = target_rotation;

            // A keep distance only applies to the final goal, not intermediate
            // waypoints.
            const float keep_distance = pathPlanner.route.size() == 1 ? cached_keep_distance : 0.0f;

            auto warp = owner.getComponent<WarpDrive>();
            auto jump = owner.getComponent<JumpDrive>();
            if ((warp || jump) && !WarpSystem::isWarpJammed(owner))
            {
                // Don't warp inside the standoff distance, or we carry too much
                // speed into it and collide with the target.
                if (warp)
                    warp->request = (rotation_diff < 30.0f && distance > 2000.0f + keep_distance) ? 1 : 0;

                if (distance > 10000.0f
                    && jump
                    && jump->delay <= 0.0f
                    && jump->charge >= jump->max_distance)
                {
                    if (rotation_diff < 1.0f)
                    {
                        float jump_distance = distance;
                        if (pathPlanner.route.size() < 2)
                        {
                            // Land outside our standoff, which includes the
                            // target's size.
                            jump_distance -= std::max(3000.0f, keep_distance + 1000.0f);
                            if (has_missiles) jump_distance -= 5000.0f;
                        }

                        float jump_limit = std::max({long_range - 5000.0f, 15000.0f, jump->max_distance - 1500.0f});
                        if (jump_distance > jump_limit)
                            jump_distance = jump_limit;

                        jump_distance += random(-1500.0f, 1500.0f);
                        JumpSystem::initializeJump(owner, jump_distance);
                    }
                }
            }

            auto impulse = owner.getComponent<ImpulseEngine>();
            if (impulse && impulse->max_speed_forward > 0.0f)
            {
                if (distance > keep_distance + impulse->max_speed_forward * 5.0f)
                    impulse->request = 1.0f;
                else
                    impulse->request = (distance - keep_distance) / (impulse->max_speed_forward * 5.0f);

                if (rotation_diff > 90.0f)
                    impulse->request = -impulse->request;
                else if (rotation_diff < 45.0f)
                    impulse->request *= 1.0f - ((rotation_diff - 45.0f) / 45.0f);
            }
        }
    }

    // Hold broadside unguided aim by re-applying the rotation and standoff
    // orders set by runAttack. This must run every frame to keep unguided tubes
    // pointed on target.
    if (has_target && unguided_side_offset != 0.0f)
    {
        if (auto ot = owner.getComponent<sp::Transform>())
        {
            if (auto tc = owner.getComponent<Target>())
            {
                if (auto tt = tc->entity.getComponent<sp::Transform>())
                {
                    const glm::vec2 position_diff = tt->getPosition() - ot->getPosition();
                    const float target_radius = getEntityRadius(tc->entity);
                    const float distance = std::max(0.0f, glm::length(position_diff) - target_radius);
                    // cached_keep_distance was set by runAttack to
                    // attack_distance + target_radius (center-to-center).
                    const float attack_distance = cached_keep_distance - target_radius;
                    const float desired_rotation = vec2ToAngle(position_diff) + unguided_side_offset;

                    if (auto thrusters = owner.getComponent<ManeuveringThrusters>())
                        thrusters->target = desired_rotation;

                    auto impulse = owner.getComponent<ImpulseEngine>();
                    if (impulse && impulse->max_speed_forward > 0.0f)
                    {
                        if (distance > attack_distance + impulse->max_speed_forward * 5.0f)
                            impulse->request = 1.0f;
                        else if (distance > attack_distance)
                            impulse->request = (distance - attack_distance) / (impulse->max_speed_forward * 5.0f);
                        else if (distance < attack_distance - impulse->max_speed_forward * 5.0f)
                            impulse->request = -1.0f;
                        else
                            impulse->request = -(attack_distance - distance) / (impulse->max_speed_forward * 5.0f);

                        // Reduce thrust if not facing the correct direction.
                        const float rotation_diff = fabs(angleDifference(desired_rotation, ot->getRotation()));
                        if (rotation_diff > 90.0f) impulse->request = -impulse->request;
                        else if (rotation_diff > 45.0f)
                            impulse->request *= (1.0f - (rotation_diff - 45.0f) / 45.0f);
                    }
                }
            }
        }
    }

    // Fire ready missiles at the current target every frame.
    if (has_target && has_missiles)
    {
        if (auto target_component = owner.getComponent<Target>())
        {
            if (auto tt = target_component->entity.getComponent<sp::Transform>())
            {
                if (auto mounts = owner.getComponent<Mounts>())
                {
                    // Launch range is measured from the tube's position on the
                    // hull to the target's hull.
                    const float target_radius = getEntityRadius(target_component->entity);
                    int missile_mount_count = 0;
                    for (auto& m : mounts->mounts)
                    {
                        if (m.type == MountType::MissileWeapon)
                            missile_mount_count++;
                    }
                    for (auto& mount : mounts->mounts)
                    {
                        if (mount.type != MountType::MissileWeapon)
                            continue;
                        if (mount.state == MountState::Loaded && missile_fire_delay <= 0.0f && canFireMissile(mount, *mounts))
                        {
                            const float distance = glm::length(tt->getPosition() - getMountWorldPosition(mount)) - target_radius;
                            if (distance >= 4500.0f)
                                continue;

                            const float target_angle = calculateFiringSolution(target_component->entity, mount);
                            if (target_angle != std::numeric_limits<float>::infinity())
                            {
                                MissileSystem::fire(owner, mount, target_angle, target_component->entity);
                                missile_fire_delay = mount.load_time / missile_mount_count / 2.0f;
                            }
                        }
                    }
                }
            }
        }
    }

    // StandGround: just rotate toward the target.
    if (has_target && (has_missiles || has_beams))
    {
        auto ai = owner.getComponent<AIController>();
        if (ai && ai->orders == AIOrder::StandGround)
        {
            if (auto ot = owner.getComponent<sp::Transform>())
            {
                if (auto tc = owner.getComponent<Target>())
                {
                    if (auto tt = tc->entity.getComponent<sp::Transform>())
                    {
                        if (auto thrusters = owner.getComponent<ManeuveringThrusters>())
                            thrusters->target = vec2ToAngle(tt->getPosition() - ot->getPosition());
                    }
                }
            }
        }
    }
}

void ShipAI::runHeavy(float delta)
{
    updateWeaponState(delta);
    if (update_target_delay <= 0.0f)
    {
        update_target_delay = random(0.25f, 0.5f);
        updateTarget();
    }

    // On a heavy frame, ensure the route gets re-planned if needed.
    m_allow_path_planning = true;
    // runAttack re-sets this if the broadside unguided hold still applies.
    // Reset here to stop runLight from holding a stale aim.
    unguided_side_offset = 0.0f;
    if (owner.hasComponent<Target>() && (has_missiles || has_beams))
        runAttack(owner.getComponent<Target>()->entity);
    else runOrders();
}

static int getDirectionIndex(float direction, float arc)
{
    if (fabs(angleDifference(direction,   0.0f)) < arc * 0.5f) return 0;
    if (fabs(angleDifference(direction,  90.0f)) < arc * 0.5f) return 1;
    if (fabs(angleDifference(direction, 180.0f)) < arc * 0.5f) return 2;
    if (fabs(angleDifference(direction, 270.0f)) < arc * 0.5f) return 3;
    return -1;
}

void ShipAI::updateWeaponState(float delta)
{
    // missile_fire_delay is decremented in runLight every frame.

    // Update the weapon state and set our main attack vector. If we have
    // missile and/or beam weapons, and what we should prefer.
    has_missiles = false;
    has_beams = false;
    beam_weapon_range = 0.0f;
    beam_mount_offset = {0.0f, 0.0f};
    best_missile_type = MW_None;

    float tube_strength_per_direction[4] = {0, 0, 0, 0};
    float beam_strength_per_direction[4] = {0, 0, 0, 0};

    //If we have weapon tubes, load them with torpedoes
    auto tubes = owner.getComponent<MissileTubes>();
    auto mounts = owner.getComponent<Mounts>();
    auto& registry = MissileWeaponDataRegistry::instance();
    if (tubes && mounts)
    {
        for (auto& mount : mounts->mounts)
        {
            if (mount.type != MountType::MissileWeapon) continue;
            if (mount.state == MountState::Empty)
            {
                int best_idx = MW_None;
                float best_strength = 0.0f;
                for (int i = 0; i < registry.getTypeCount(); i++)
                {
                    if (tubes->storage[i] > 0 && mount.canLoad(i))
                    {
                        float strength = getMissileWeaponStrength(i);
                        if (strength > best_strength)
                        {
                            best_strength = strength;
                            best_idx = i;
                        }
                    }
                }
                if (best_idx >= 0)
                    MissileSystem::startLoad(owner, mount, best_idx);
            }

            if (mount.state == MountState::Loading || mount.state == MountState::Loaded || mount.state == MountState::Firing)
            {
                int index = getDirectionIndex(mount.direction, 90);
                if (index >= 0)
                    tube_strength_per_direction[index] += getMissileWeaponStrength(mount.type_loaded) / mount.load_time;
            }
        }
    }

    if (mounts)
    {
        for (auto& mount : mounts->mounts)
        {
            if (mount.type != MountType::BeamWeapon)
                continue;
            if (mount.range > 0.0f)
            {
                int index = getDirectionIndex(mount.direction, mount.arc);
                if (index >= 0 && mount.cycle_time > 0.0f)
                    beam_strength_per_direction[index] += mount.damage / mount.cycle_time;
            }
        }
    }

    int best_tube_index = -1;
    float best_tube_strength = 0.0f;
    int best_beam_index = -1;
    float best_beam_strength = 0.0f;
    for (int n = 0; n < 4; n++)
    {
        if (best_tube_strength < tube_strength_per_direction[n])
        {
            best_tube_index = n;
            best_tube_strength = tube_strength_per_direction[n];
        }
        if (best_beam_strength < beam_strength_per_direction[n])
        {
            best_beam_index = n;
            best_beam_strength = beam_strength_per_direction[n];
        }
    }

    has_beams = best_beam_index > -1;
    has_missiles = best_tube_index > -1;

    if (has_beams && mounts)
    {
        // Figure out our beam weapon range, along with the average position of
        // the mounts providing it, so range checks can be made from the mounts
        // instead of the ship's center.
        for (auto& mount : mounts->mounts)
        {
            if (mount.type != MountType::BeamWeapon) continue;
            if (mount.range > 0.0f)
            {
                int index = getDirectionIndex(mount.direction, mount.arc);
                if (index == best_beam_index && mount.cycle_time > 0.0f)
                {
                    const float weight = (mount.damage / mount.cycle_time) / beam_strength_per_direction[index];
                    beam_weapon_range += mount.range * weight;
                    beam_mount_offset += mount.getMountPositionVec2() * weight;
                }
            }
        }
    }

    // Prioritize available missiles to ensure stronger missiles are fired
    // first.
    if (has_missiles && mounts)
    {
        float best_strength = 0.0f;
        for (auto& mount : mounts->mounts)
        {
            if (mount.type != MountType::MissileWeapon) continue;
            if (mount.state == MountState::Loading
                || mount.state == MountState::Loaded
                || mount.state == MountState::Firing)
            {
                float strength = getMissileWeaponStrength(mount.type_loaded);
                if (strength > best_strength)
                {
                    best_strength = strength;
                    best_missile_type = mount.type_loaded;
                }
            }
        }
    }

    int direction_index = best_tube_index;
    float* strength_per_direction = tube_strength_per_direction;

    // Prefer beams only if no missiles remain.
    if (!has_missiles && has_beams)
    {
        direction_index = best_beam_index;
        strength_per_direction = beam_strength_per_direction;
    }

    switch (direction_index)
    {
    case -1:
    case 0:
        weapon_direction = EWeaponDirection::Front;
        break;
    case 1:
    case 3:
        if (fabs(strength_per_direction[1] - strength_per_direction[3]) < 1.0f)
            weapon_direction = EWeaponDirection::Side;
        else if (direction_index == 1)
            weapon_direction = EWeaponDirection::Right;
        else
            weapon_direction = EWeaponDirection::Left;
        break;
    case 2:
        weapon_direction = EWeaponDirection::Rear;
        break;
    }
}

void ShipAI::updateTarget()
{
    auto ot = owner.getComponent<sp::Transform>();
    if (!ot) return;

    auto ai = owner.getComponent<AIController>();
    if (!ai) return;

    auto position = ot->getPosition();
    sp::ecs::Entity target = owner.hasComponent<Target>()
        ? owner.getComponent<Target>()->entity
        : sp::ecs::Entity{};
    sp::ecs::Entity new_target;

    // Check if we lost our target because it entered a nebula.
    if (target && RadarBlockSystem::isRadarBlockedFrom(position, target, short_range))
    {
        // When we're roaming, and we lost our target in a nebula, set the
        // "fly to" position to the last known position of the enemy target.
        if (ai->orders == AIOrder::Roaming)
        {
            ai->orders = AIOrder::Roaming;
            if (auto tt = target.getComponent<sp::Transform>())
                ai->order_target_location = tt->getPosition();
        }

        target = {};
    }

    // If the target is no longer an enemy, clear the target.
    if (target && Faction::getRelation(owner, target) != FactionRelation::Enemy)
        target = {};

    // Clear targets that weapons cannot select.
    if (auto hull = target.getComponent<Hull>())
        if (!hull->targetable) target = {};

    // If we're roaming, select the best target within long-range radar range.
    if (ai->orders == AIOrder::Roaming)
    {
        if (target)
            new_target = findBestTarget(position, short_range + 2000.0f);
        else
            new_target = findBestTarget(position, long_range);
    }

    // If we're holding ground or flying toward a destination, select only
    // targets within 2U of our short-range radar range.
    if (ai->orders == AIOrder::StandGround || ai->orders == AIOrder::FlyTowards)
        new_target = findBestTarget(position, short_range + 2000.0f);

    // If we're defending a position, select only targets within 2U of our
    // short-range radar range.
    if (ai->orders == AIOrder::DefendLocation)
        new_target = findBestTarget(ai->order_target_location, short_range + 2000.0f);

    // If we're flying in formation, select targets only within short-range
    // radar range.
    if (ai->orders == AIOrder::FlyFormation && ai->order_target)
    {
        if (auto order_target_target = ai->order_target.getComponent<Target>())
        {
            if (auto ottt = order_target_target->entity.getComponent<sp::Transform>())
            {
                if (glm::length2(ottt->getPosition() - position) < short_range*short_range)
                    new_target = order_target_target->entity;
            }
        }
    }

    // If we're defending a target, select only targets within 2U of our
    // short-range radar range.
    if (ai->orders == AIOrder::DefendTarget && ai->order_target)
    {
        if (auto ott = ai->order_target.getComponent<sp::Transform>())
            new_target = findBestTarget(ott->getPosition(), short_range + 2000.0f);
    }

    if (ai->orders == AIOrder::Attack) new_target = ai->order_target;

    // Check if we need to drop the current target.
    if (auto tt = target.getComponent<sp::Transform>())
    {
        float target_distance = glm::length(tt->getPosition() - position);

        // Release the target if it moves more than short-range radar range +
        // 3U away from us or our destination.
        if ((ai->orders == AIOrder::StandGround
            || ai->orders == AIOrder::DefendLocation
            || ai->orders == AIOrder::DefendTarget
            || ai->orders == AIOrder::FlyTowards) && (target_distance > short_range + 3000.0f)
        ) {
            target = {};
        }

        // If we're flying in formation, release the target if it moves more
        // than short-range radar range + 1U away from us.
        if (ai->orders == AIOrder::FlyFormation && target_distance > short_range + 1000.0f)
            target = {};

        // Don't target anything if we're idling, flying blind, or docking.
        if (ai->orders == AIOrder::Idle
            || ai->orders == AIOrder::FlyTowardsBlind
            || ai->orders == AIOrder::Dock
        ) target = {};
    }

    // Check if we want to switch to a new target.
    if (auto hull = new_target.getComponent<Hull>())
        if (!hull->targetable) new_target = {};
    if (new_target)
        if (!target || betterTarget(new_target, target)) target = new_target;

    // If we still don't have a target, set that on the owner.
    if (!target) owner.removeComponent<Target>();
    // Otherwise, set the new target on the owner.
    else owner.getOrAddComponent<Target>().setEntity(target);
}

void ShipAI::runOrders()
{
    auto ai = owner.getComponent<AIController>();
    if (!ai) return;

    auto docking_port = owner.getComponent<DockingPort>();
    const float radius = getEntityRadius(owner);

    // When we aren't attacking a target, follow orders.
    switch (ai->orders)
    {
    // Don't do anything, don't even attack.
    case AIOrder::Idle:
        pathPlanner.clear();
        break;
    // Fly around and engage at will, without a clear target.
    case AIOrder::Roaming:
        // Could mean:
        // 1) we are looking for a target
        // 2) we ran out of missiles
        // 3) we have no weapons
        if (auto ot = owner.getComponent<sp::Transform>())
        {
            if (has_missiles || has_beams)
            {
                // If our current target coords are 0,0, reinitalize them to
                // our current position.
                if (ai->order_target_location == glm::vec2(0.0f, 0.0f))
                    ai->order_target_location = ot->getPosition();

                // If we're within 1U of an existing destination, find new
                // coordinates within our long-range radar range. Target
                // acquisition occurs in updateTarget().
                auto diff = ai->order_target_location - ot->getPosition();
                if (glm::length2(diff) < 1000000.00f /* 1000.0f * 1000.0f */)
                {
                    ai->orders = AIOrder::Roaming;
                    ai->order_target_location = ot->getPosition() + glm::vec2(random(-long_range, long_range), random(-long_range, long_range));
                }

                flyTowards(ai->order_target_location);
            }
            else
            {
                auto tubes = owner.getComponent<MissileTubes>();
                auto mounts = owner.getComponent<Mounts>();
                bool has_missile_weapon_mount = false;

                if (mounts)
                {
                    for (auto& m : mounts->mounts)
                    {
                        if (m.type == MountType::MissileWeapon)
                        {
                            has_missile_weapon_mount = true;
                            break;
                        }
                    }
                }
                if (tubes && has_missile_weapon_mount)
                {
                    // Find an entity that can re-stock our weapons.
                    if (auto new_target = findBestMissileRestockTarget(ot->getPosition(), long_range))
                    {
                        ai->orders = AIOrder::Retreat;
                        ai->order_target = new_target;
                    }
                    else
                    {
                        auto diff = ai->order_target_location - ot->getPosition();
                        if (glm::length2(diff) < 1000000.00f /* 1000.0f * 1000.0f */)
                        {
                            ai->orders = AIOrder::Roaming;
                            ai->order_target_location = ot->getPosition() + glm::vec2(random(-long_range, long_range), random(-long_range, long_range));
                        }
                        flyTowards(ai->order_target_location);
                    }
                }
                else pathPlanner.clear();
            }
        }
        break;
    // Keep current position, do not fly away, but attack nearby targets.
    case AIOrder::StandGround:
        pathPlanner.clear();
        break;
    // Fly towards [order_target_location], attacking enemies that get too close, but disengage and continue when enemy is too far.
    case AIOrder::FlyTowards:
    // Fly towards [order_target_location], not attacking anything.
    case AIOrder::FlyTowardsBlind:
        flyTowards(ai->order_target_location);
        if (auto ot = owner.getComponent<sp::Transform>())
        {
            if (glm::length2(ot->getPosition() - ai->order_target_location) < radius * radius)
            {
                if (ai->orders == AIOrder::FlyTowards)
                    ai->orders = AIOrder::DefendLocation;
                else ai->orders = AIOrder::Idle;
            }
        }
        break;
    // Defend against enemies getting close to [order_target_location]
    case AIOrder::DefendLocation:
        if (auto ot = owner.getComponent<sp::Transform>())
        {
            glm::vec2 target_position = ai->order_target_location;
            target_position += vec2FromAngle(vec2ToAngle(target_position - ot->getPosition()) + 170.0f) * 1500.0f;
            flyTowards(target_position);
        }
        break;
    // Defend against enemies getting close to [order_target] (falls back to
    // AIOrder::Roaming if the target is destroyed).
    case AIOrder::DefendTarget:
        if (auto tt = ai->order_target.getComponent<sp::Transform>())
        {
            if (auto ot = owner.getComponent<sp::Transform>())
            {
                auto target_position = tt->getPosition();
                const float circle_distance = 3000.0f + getEntityRadius(ai->order_target);
                target_position += vec2FromAngle(vec2ToAngle(target_position - ot->getPosition()) + 170.0f) * circle_distance;
                flyTowards(target_position);
            }
        }
        // We lost our defending target, so just start roaming.
        else ai->orders = AIOrder::Roaming;
        break;
    // Fly to [order_target_location] in formation, offset from [order_target].
    case AIOrder::FlyFormation:
        if (ai->order_target)
            flyFormation(ai->order_target, ai->order_target_location);
        else ai->orders = AIOrder::Roaming;
        break;
    // Specifically attack [order_target].
    case AIOrder::Attack:
        pathPlanner.clear();
        break;
    // Retreat to the target, and seek a target that will repair or restock us.
    case AIOrder::Retreat:
        if ((docking_port && docking_port->state == DockingPort::State::Docked && docking_port->target) && ai->order_target)
        {
            bool allow_undock = true;

            if (auto bay = docking_port->target.getComponent<DockingBay>())
            {
                if (bay->flags & DockingBay::RestockMissiles)
                {
                    if (auto tubes = owner.getComponent<MissileTubes>())
                    {
                        for (int n = 0; n < MissileWeaponDataRegistry::instance().getTypeCount(); n++)
                        {
                            if (tubes->storage[n] < tubes->storage_max[n])
                            {
                                allow_undock = false;
                                break;
                            }
                        }
                    }
                }

                if (bay->flags & DockingBay::Repair)
                {
                    auto hull = owner.getComponent<Hull>();
                    if (hull && hull->current < hull->max) allow_undock = false;
                }
            }

            if (allow_undock)
            {
                ai->orders = AIOrder::Roaming;
                break;
            }
        }
        else if (auto ot = owner.getComponent<sp::Transform>())
        {
            auto new_target = findBestMissileRestockTarget(ot->getPosition(), relay_range);

            if (new_target)
            {
                ai->orders = AIOrder::Retreat;
                ai->order_target = new_target;
            }
        }
        // Fall through to docking or roaming.
        [[fallthrough]];
    // Dock with [order_target].
    case AIOrder::Dock:
        if (ai->order_target && docking_port)
        {
            if (docking_port->state == DockingPort::State::NotDocking || docking_port->target != ai->order_target)
            {
                auto ott = ai->order_target.getComponent<sp::Transform>();
                auto ot = owner.getComponent<sp::Transform>();

                if (ot && ott)
                {
                    auto target_position = ott->getPosition();
                    auto diff = ot->getPosition() - target_position;
                    const float dist = glm::length(diff);

                    if (dist < 600.0f + getEntityRadius(ai->order_target))
                        DockingSystem::requestDock(owner, ai->order_target);
                    else flyTowards(target_position, 500.0f);
                }
                else if (ott && docking_port->state == DockingPort::State::Docked)
                    DockingSystem::requestUndock(owner);
            }
        }
        // If there's nothing to dock to, fall back to roaming.
        else ai->orders = AIOrder::Roaming;
        break;
    }
}

void ShipAI::runAttack(sp::ecs::Entity target)
{
    // Attack only if we have an AIController, and both us and the target have
    // Transforms.
    auto ai = owner.getComponent<AIController>();
    if (!ai) return;
    auto ot = owner.getComponent<sp::Transform>();
    if (!ot) return;
    auto tt = target.getComponent<sp::Transform>();
    if (!tt) return;

    // Define the attack approach distance from the target's collider.
    // - Default to 4U for most missile weapons.
    // - Approach to 70% of max beam range if using beam weapons, to keep
    //   targets far enough within beam range to pursue if they attempt to
    //   escape.
    // - Approach at 2.5U if using HVLI missiles, to improve hit chances without
    //   overcommitting.
    auto position_diff = tt->getPosition() - ot->getPosition();
    const float center_distance = glm::length(position_diff);

    float attack_distance = 4000.0f;
    if (has_beams)
    {
        // Measure beam range from the mounts.
        float effective_beam_range = beam_weapon_range;
        if (center_distance > 0.0f)
            effective_beam_range += glm::dot(rotateVec2(beam_mount_offset, ot->getRotation()), position_diff / center_distance);
        attack_distance = std::max(0.0f, effective_beam_range) * 0.7f;
    }
    else if (has_missiles && MissileWeaponDataRegistry::instance().getTurnrate(best_missile_type) == 0.0f)
        attack_distance = 2500.0f;

    // Measure range to the target's collider.
    const float target_radius = getEntityRadius(target);
    const float distance = std::max(0.0f, center_distance - target_radius);

    // Attack with missiles, if we have weapon tubes.
    if (has_missiles)
    {
        if (auto mounts = owner.getComponent<Mounts>())
        {
            int missile_mount_count = 0;
            for (auto& m : mounts->mounts)
                if (m.type == MountType::MissileWeapon) missile_mount_count++;

            for (auto& mount : mounts->mounts)
            {
                if (mount.type != MountType::MissileWeapon) continue;

                if (mount.state == MountState::Loaded && missile_fire_delay <= 0.0f && canFireMissile(mount, *mounts))
                {
                    // Measure launch range measured from the mount's position to the
                    // target's collider.
                    const float mount_distance = glm::length(tt->getPosition() - getMountWorldPosition(mount)) - target_radius;
                    if (mount_distance >= 4500.0f) continue;

                    const float target_angle = calculateFiringSolution(target, mount);
                    if (target_angle != std::numeric_limits<float>::infinity())
                    {
                        MissileSystem::fire(owner, mount, target_angle, target);
                        missile_fire_delay = mount.load_time / missile_mount_count / 2.0f;
                    }
                }
            }
        }
    }

    // If standing our ground, rotate only to face our weapons at the taget.
    if (ai->orders == AIOrder::StandGround)
    {
        if (auto thrusters = owner.getComponent<ManeuveringThrusters>())
            thrusters->target = vec2ToAngle(position_diff);
    }
    // Otherwise, pursue.
    else
    {
        // Unguided missiles require the firing ship to maintain aim by
        // rotating. Hold only at attack range, and fall through to the
        // broadside-beam branch outside of attack range.
        if (MissileWeaponDataRegistry::instance().getTurnrate(best_missile_type) == 0.0f
            && (weapon_direction == EWeaponDirection::Side || weapon_direction == EWeaponDirection::Left || weapon_direction == EWeaponDirection::Right)
            && distance <= attack_distance + 250.0f)
        {
            // Cache standoff as a center-to-center distance.
            cached_keep_distance = attack_distance + target_radius;

            // Calculate the angle to the target.
            auto target_position = tt->getPosition();
            auto diff = target_position - ot->getPosition();
            float angle_to_target = vec2ToAngle(diff);

            // Determine which side to face toward the target, and remember
            // it so runLight can re-apply this hold between heavy frames.
            if (weapon_direction == EWeaponDirection::Left)
                unguided_side_offset = 90.0f;
            else if (weapon_direction == EWeaponDirection::Right)
                unguided_side_offset = -90.0f;
            else if (fabs(angleDifference(ot->getRotation(), angle_to_target + 90.0f)) < fabs(angleDifference(ot->getRotation(), angle_to_target - 90.0f)))
                unguided_side_offset = 90.0f;
            else
                unguided_side_offset = -90.0f;
            const float desired_rotation = angle_to_target + unguided_side_offset;

            // Drop stale routes so that runLight doesn't fight the hold.
            pathPlanner.clear();

            // Override movement orders to maintain unguided missile firing
            // position.
            if (auto thrusters = owner.getComponent<ManeuveringThrusters>())
                thrusters->target = desired_rotation;

            auto impulse = owner.getComponent<ImpulseEngine>();
            if (impulse && impulse->max_speed_forward > 0.0f)
            {
                if (distance > attack_distance + impulse->max_speed_forward * 5.0f)
                    impulse->request = 1.0f;
                else if (distance > attack_distance)
                    impulse->request = (distance - attack_distance) / (impulse->max_speed_forward * 5.0f);
                else if (distance < attack_distance - impulse->max_speed_forward * 5.0f)
                    impulse->request = -1.0f;
                else
                    impulse->request = -(attack_distance - distance) / (impulse->max_speed_forward * 5.0f);

                // Reduce thrust if not facing the correct direction.
                const float rotation_diff = fabs(angleDifference(desired_rotation, ot->getRotation()));
                if (rotation_diff > 90.0f) impulse->request = -impulse->request;
                else if (rotation_diff > 45.0f)
                    impulse->request *= (1.0f - (rotation_diff - 45.0f) / 45.0f);
            }
        }
        // If we have broadside beams, determine from which direction we want to
        // attack.
        else if (weapon_direction == EWeaponDirection::Side
            || weapon_direction == EWeaponDirection::Left
            || weapon_direction == EWeaponDirection::Right
        ) {
            auto target_position = tt->getPosition();
            auto diff = target_position - ot->getPosition();
            float angle = vec2ToAngle(diff);

            if ((weapon_direction == EWeaponDirection::Side && angleDifference(angle, ot->getRotation()) > 0)
                || weapon_direction == EWeaponDirection::Left
            ) angle += 160.0f;
            else angle -= 160.0f;

            // Add the target's radius back to orbit around the target's center.
            target_position += vec2FromAngle(angle) * (attack_distance + target_radius);
            flyTowards(target_position, 0);
        }
        // If we're not in range, get into attack_distance range. The keep
        // distance is measured to the target's center, so add its radius to
        // stand off from the hull instead of flying into it.
        else flyTowards(tt->getPosition(), attack_distance + target_radius);
    }
}

void ShipAI::flyTowards(glm::vec2 target, float keep_distance)
{
    auto docking_port = owner.getComponent<DockingPort>();
    auto ot = owner.getComponent<sp::Transform>();

    // If we don't have a transform, we might be internally docked.
    // But we want to move now, so undock.
    if (!ot)
    {
        if (docking_port && docking_port->state == DockingPort::State::Docked)
            DockingSystem::requestUndock(owner);

        // Otherwise, we don't have a position, so we can't fly toward anything.
        LOG(Warning, "[ai] Fly Toward order issued to entity ", owner.toString(), " without a Transform.");

        return;
    }

    float my_radius = getEntityRadius(owner);
    if (my_radius <= 0.0f) my_radius = 300.0f;

    // Remember the standoff so runLight's cached-route movement and warp gating
    // use the same keep distance as this heavy update.
    cached_keep_distance = keep_distance;

    // Throttle expensive pathfinding for ships with an existing route.
    // When async pathfinding is available, offload A* to a worker thread.
    if (pathPlanner.route.empty() || (pathfind_cooldown <= 0.0f && m_allow_path_planning))
    {
        pathPlanner.planAsync(my_radius, ot->getPosition(), target, owner);
        if (pathPlanner.route.size() > 1 || pathPlanner.hasPendingAsyncJob())
            pathfind_cooldown = 0.5f + random(0.0f, 0.5f);
    }

    // If we have a path, run it.
    if (pathPlanner.route.size() > 0)
    {
        // We're moving now, so don't dock.
        if (docking_port)
        {
            if (docking_port->state == DockingPort::State::Docked)
                DockingSystem::requestUndock(owner);
            else if (docking_port->state == DockingPort::State::Docking)
                DockingSystem::abortDock(owner);
        }

        // Get the angle and distance to our target.
        auto diff = pathPlanner.route[0] - ot->getPosition();
        float distance = glm::length(diff);
        auto target_rotation = vec2ToAngle(diff);
        float rotation_diff = fabs(angleDifference(target_rotation, ot->getRotation()));

        // Rotate toward the target.
        if (auto thrusters = owner.getComponent<ManeuveringThrusters>())
            thrusters->target = target_rotation;

        // A keep distance only applies to the final goal, not intermediate
        // waypoints.
        if (pathPlanner.route.size() > 1) keep_distance = 0.0f;

        auto warp = owner.getComponent<WarpDrive>();
        auto jump = owner.getComponent<JumpDrive>();
        if ((warp || jump) && !WarpSystem::isWarpJammed(owner))
        {
            // Don't warp inside the standoff distance, or we carry too much
            // speed into it and collide with the target.
            if (warp)
                warp->request = (rotation_diff < 30.0f && distance > 2000.0f + keep_distance) ? 1 : 0;

            if (distance > 10000.0f
                && jump
                && jump->delay <= 0.0f
                && jump->charge >= jump->max_distance
            ) {
                if (rotation_diff < 1.0f)
                {
                    float jump_distance = distance;

                    // If the route's long and we can jump, jump.
                    if (pathPlanner.route.size() < 2)
                    {
                        // Land outside our standoff, which includes the
                        // target's size.
                        jump_distance -= std::max(3000.0f, keep_distance + 1000.0f);
                        // Land farther from the target if it has missiles.
                        if (has_missiles) jump_distance -= 5000.0f;
                    }

                    // Limit our jumps to either long-range radar range - 5U,
                    // 15U, or our max jump distance, whichever is larger.
                    float jump_limit = std::max({long_range - 5000.0f, 15000.0f, jump->max_distance - 1500.0f});
                    if (jump_distance > jump_limit) jump_distance = jump_limit;

                    jump_distance += random(-1500.0f, 1500.0f);
                    JumpSystem::initializeJump(owner, jump_distance);
                }
            }
        }

        auto impulse = owner.getComponent<ImpulseEngine>();
        if (impulse && impulse->max_speed_forward > 0.0f)
        {
            if (distance > keep_distance + impulse->max_speed_forward * 5.0f)
                impulse->request = 1.0f;
            else
                impulse->request = (distance - keep_distance) / (impulse->max_speed_forward * 5.0f);

            if (rotation_diff > 90.0f) impulse->request = -impulse->request;
            else if (rotation_diff < 45.0f)
                impulse->request *= 1.0f - ((rotation_diff - 45.0f) / 45.0f);
        }
    }
}

void ShipAI::flyFormation(sp::ecs::Entity target, glm::vec2 offset)
{
    // If we're not AI contorlled, we can't do this.
    auto ai = owner.getComponent<AIController>();
    if (!ai) return;

    // Reset runLight cached-route movement.
    cached_keep_distance = 0.0f;

    // If we don't have a Transform (don't exist, are internally docked), we
    // can't fly in formation.
    auto ot = owner.getComponent<sp::Transform>();
    if (!ot) return;

    // If our flight lead doesn't exist, we can't do this.
    // TODO: Can we still follow the flight lead if it's internally docked?
    auto tt = target.getComponent<sp::Transform>();
    if (!tt) return;

    // If we lack propulsion, we can't do this.
    // TODO: Jump/warp only formations?
    auto impulse = owner.getComponent<ImpulseEngine>();
    if (!impulse) return;

    auto target_position = tt->getPosition() + rotateVec2(ai->order_target_location, tt->getRotation());
    float my_radius = getEntityRadius(owner);

    if (my_radius <= 0.0f) my_radius = 300.0f;

    if (pathPlanner.route.empty() || (pathfind_cooldown <= 0.0f && m_allow_path_planning))
    {
        // Collect all formation entity IDs so the async worker can exclude
        // the leader and other wingmen from obstacle checks, matching the
        // sync plan() isFormationObstacle() behavior.
        std::vector<uint32_t> formation_ids;
        formation_ids.push_back(target.getIndex());
        for (auto [entity, ctrl] : sp::ecs::Query<AIController>())
        {
            if (ctrl.orders == AIOrder::FlyFormation && ctrl.order_target == target)
                formation_ids.push_back(entity.getIndex());
        }

        pathPlanner.planAsync(my_radius, ot->getPosition(), target_position, owner, formation_ids);
        // Stagger pathfinding cooldowns to prevent thundering-herd issues.
        if (pathPlanner.route.size() > 1 || pathPlanner.hasPendingAsyncJob())
            pathfind_cooldown = 0.5f + random(0.0f, 0.5f);
    }

    if (pathPlanner.route.size() == 1)
    {
        auto thrusters = owner.getComponent<ManeuveringThrusters>();

        auto docking_port = owner.getComponent<DockingPort>();
        if (docking_port && docking_port->state == DockingPort::State::Docked)
            DockingSystem::requestUndock(owner);
        else if (docking_port && docking_port->state == DockingPort::State::Docking)
            DockingSystem::abortDock(owner);

        auto diff = target_position - ot->getPosition();
        float distance = glm::length(diff);

        // Move in formation.
        float r = getEntityRadius(owner) * 5.0f;
        if (r <= 0.0f) r = 100.0f;
        auto target_rotation = vec2ToAngle(diff);

        if (distance > r * 3) flyTowards(target_position);
        else if (distance > r)
        {
            // Match the leader's velocity and smooth impulse changes.
            auto target_physics = target.getComponent<sp::Physics>();
            float leader_speed = 0.0f;
            if (target_physics)
                leader_speed = glm::length(target_physics->getVelocity());
            float max_speed = impulse->max_speed_forward > 0.0f
                ? impulse->max_speed_forward
                : 1.0f;

            float distance_ratio = distance / (r * 3.0f);
            float prop_gain = distance_ratio * 0.5f;
            float desired_speed = std::min(1.0f, leader_speed / max_speed + prop_gain);

            float angle_diff = fabs(angleDifference(target_rotation, ot->getRotation()));
            impulse->request = angle_diff > 90.0f
                ? -desired_speed
                : desired_speed;
        }
        else
        {
            if (distance > r * 0.5f)
            {
                target_rotation += angleDifference(target_rotation, tt->getRotation()) * (1.0f - distance / r);
                impulse->request = distance / r;
            }
            else
            {
                target_rotation = tt->getRotation();
                impulse->request = 0.0f;
            }
        }

        if (thrusters) thrusters->target = target_rotation;
    }
    else flyTowards(target_position);
}

sp::ecs::Entity ShipAI::findBestTarget(glm::vec2 position, float radius)
{
    float target_score = 0.0f;
    sp::ecs::Entity target;
    auto ot = owner.getComponent<sp::Transform>();
    auto owner_position = ot->getPosition();

    for (auto entity : sp::CollisionSystem::queryArea(position - glm::vec2(radius, radius), position + glm::vec2(radius, radius)))
    {
        auto hull = entity.getComponent<Hull>();
        if (!hull || !hull->targetable
            || Faction::getRelation(owner, entity) != FactionRelation::Enemy
            || entity == target
        ) continue;
        if (RadarBlockSystem::isRadarBlockedFrom(owner_position, entity, short_range))
            continue;

        const float score = targetScore(entity);
        if (score == std::numeric_limits<float>::min()) continue;

        if (!target || score > target_score)
        {
            target = entity;
            target_score = score;
        }
    }

    return target;
}

float ShipAI::targetScore(sp::ecs::Entity target)
{
    auto ot = owner.getComponent<sp::Transform>();
    if (!ot) return std::numeric_limits<float>::min();

    auto tt = target.getComponent<sp::Transform>();
    if (!tt) return std::numeric_limits<float>::min();

    auto impulse = owner.getComponent<ImpulseEngine>();
    auto thrusters = owner.getComponent<ManeuveringThrusters>();
    auto position_difference = tt->getPosition() - ot->getPosition();
    float distance = glm::length(position_difference);
    //auto position_difference_normal = position_difference / distance;
    //float rel_velocity = dot(target->getVelocity(), position_difference_normal) - dot(getVelocity(), position_difference_normal);
    float angle_difference = angleDifference(ot->getRotation(), vec2ToAngle(position_difference));

    // Choose a target by calculating a threat score based on its components,
    // distance, and state.
    float score = -distance - std::abs(angle_difference / (thrusters ? thrusters->speed : 10.0f) * (impulse ? impulse->max_speed_forward : 0.0f)) * 1.5f;

    // Take out entiites with weapons before attacking defenseless entities.
    if (target.hasComponent<Mounts>()) score += 5000.0f;
    // Docking Bay ships usually have escorts, so prioritize them.
    if (target.hasComponent<DockingBay>()) score -= 1500.0f;

    // Generally disregard probes, especially if more than 5U away.
    if (target.hasComponent<AllowRadarLink>())
    {
        score -= 10000.0f;
        // Ignore distant probes.
        if (distance > 5000.0f) return std::numeric_limits<float>::min();
    }

    // Prioritize entities that have missiles over those that don't.
    if (distance < 5000.0f && has_missiles) score += 500.0f;

    // If a target's in beam range, prioritize it. Range and arc are measured
    // from each mount's position on the hull, not the ship's center, matching
    // the beam weapon system.
    if (auto mounts_comp = owner.getComponent<Mounts>())
    {
        const float target_radius = getEntityRadius(target);
        for (auto& mount : mounts_comp->mounts)
        {
            if (mount.type != MountType::BeamWeapon) continue;
            const auto to_target = tt->getPosition() - getMountWorldPosition(mount);
            if (glm::length(to_target) - target_radius < mount.range)
            {
                const float mount_bearing = vec2ToAngle(to_target) - ot->getRotation();
                if (fabs(angleDifference(mount_bearing, mount.direction)) < mount.arc * 0.5f)
                    score += 1000.0f;
            }
        }
    }

    return score;
}

bool ShipAI::betterTarget(sp::ecs::Entity new_target, sp::ecs::Entity current_target)
{
    const float new_score = targetScore(new_target);
    const float current_score = targetScore(current_target);

    // Ignore targets if their score is the lowest possible value.
    if (new_score == std::numeric_limits<float>::min()) return false;
    if (current_score == std::numeric_limits<float>::min()) return true;

    // Switch to a new target if it's significantly better.
    if (new_score > current_score * 1.5f) return true;
    if (new_score > current_score + 5000.0f) return true;
    return false;
}

bool ShipAI::canFireMissile(const Mount& mount, const Mounts& mounts) const
{
    auto& registry = MissileWeaponDataRegistry::instance();
    // TOOD: Key on missile's homing capability, not literal missile type name.
    if (mount.type_loaded < 0 || registry.getNameForIndex(mount.type_loaded) != "HVLI")
        return true;

    for (const auto& other : mounts.mounts)
    {
        if (&other == &mount) continue;
        if (other.type != MountType::MissileWeapon) continue;
        if (other.state != MountState::Firing) continue;
        if (other.type_loaded < 0) continue;
        if (registry.getNameForIndex(other.type_loaded) != "HVLI") continue;
        if (fabs(angleDifference(other.direction, mount.direction)) <= 2.0f) return false;
    }
    return true;
}

glm::vec2 ShipAI::getMountWorldPosition(const Mount& mount) const
{
    if (auto ot = owner.getComponent<sp::Transform>())
        return ot->getPosition() + rotateVec2(mount.getMountPositionVec2(), ot->getRotation());
    return {};
}

float ShipAI::calculateFiringSolution(sp::ecs::Entity target, const Mount& mount)
{
    // If we don't exist, we can't shoot.
    auto ot = owner.getComponent<sp::Transform>();
    if (!ot) return std::numeric_limits<float>::infinity();

    // If the target doesn't have a Transform, we can't hit it.
    auto tt = target.getComponent<sp::Transform>();
    if (!tt) return std::numeric_limits<float>::infinity();

    // Never fire missiles at scan probes.
    if (target.hasComponent<MoveTo>() && target.hasComponent<ShareShortRangeRadar>())
        return std::numeric_limits<float>::infinity();

    int type = mount.type_loaded;

    // Determine whether a non-hostile ship might be damaged by a missile attack
    // on a line of fire within our short-range radar range.
    // TODO: Make this actually work, because they frequently blast each other.
    auto target_position = tt->getPosition();
    // Measure from the tube's position on the hull, since that's where the
    // missile is actually launched from.
    const float target_distance = glm::length(getMountWorldPosition(mount) - target_position);
    const float search_distance = std::min(short_range, target_distance + 500.0f);
    const float fire_angle = ot->getRotation() + mount.direction;
    const float search_angle = 5.0f;

    // Attempt to confirm that the missle won't hit a friendly.
    for (auto entity : sp::CollisionSystem::queryArea(ot->getPosition() - glm::vec2(search_distance, search_distance), ot->getPosition() + glm::vec2(search_distance, search_distance)))
    {
        if (Faction::getRelation(owner, entity) != FactionRelation::Enemy
            && entity.hasComponent<Hull>()
            && (entity.hasComponent<ImpulseEngine>() || entity.hasComponent<DockingBay>()))
        {
            if (auto t = entity.getComponent<sp::Transform>())
            {
                // Ship in research triangle.
                const auto owner_to_obj = t->getPosition() - ot->getPosition();
                const float heading_to_obj = vec2ToAngle(owner_to_obj);
                const float angle_from_heading_to_fire_angle = std::abs(angleDifference(heading_to_obj, fire_angle));

                if (angle_from_heading_to_fire_angle < search_angle)
                    return std::numeric_limits<float>::infinity();
            }
        }
    }

    // Custom unguided missile targeting for AI, as the calculate firing
    // solution.
    if (MissileWeaponDataRegistry::instance().getTurnrate(type) == 0.0f)
    {
        const MissileWeaponDataRegistry& mwd_reg = MissileWeaponDataRegistry::instance();
        float data_speed = mwd_reg.getSpeed(type);
        if (data_speed <= 0.0f)
            return std::numeric_limits<float>::infinity();

        // Aim the mount directly at the predicted intercept point.
        // Must lead the target _before_ computing the aim angle.
        const glm::vec2 mount_position = getMountWorldPosition(mount);
        glm::vec2 target_velocity{0.0f, 0.0f};
        if (auto physics = target.getComponent<sp::Physics>())
            target_velocity = physics->getVelocity();

        glm::vec2 aim_position = tt->getPosition();
        float aim_angle = vec2ToAngle(aim_position - mount_position);
        for (int iteration = 0; iteration < 2; iteration++)
        {
            float fly_time = glm::length(aim_position - mount_position) / data_speed;
            aim_position = tt->getPosition() + target_velocity * fly_time;
            aim_angle = vec2ToAngle(aim_position - mount_position);
        }

        // Fire only when the tube is pointing toward the aim point.
        // Also Physics::size is the radius for circle colliders but the full
        // extent of rectangle colliders, so halve the size on rectangles.
        float target_radius = 100.0f;
        if (auto physics = target.getComponent<sp::Physics>())
        {
            if (physics->getShape() == sp::Physics::Shape::Circle)
                target_radius = physics->getSize().x;
            else
                target_radius = 0.5f * physics->getSmallestDimension();
        }
        if (target_radius <= 0.0f) target_radius = 100.0f;

        // If the aim angle is within the error range, return it.
        const glm::vec2 fire_direction = vec2FromAngle(fire_angle);
        const glm::vec2 to_aim = aim_position - mount_position;
        if (std::abs(angleDifference(aim_angle, fire_angle)) < 80.0f
            && std::abs(to_aim.x * fire_direction.y - to_aim.y * fire_direction.x) < target_radius)
            return aim_angle;

        // Otherwise, we got nothin
        return std::numeric_limits<float>::infinity();
    }

    if (MissileWeaponDataRegistry::instance().explodesOnTimeout(type))
    {
        auto target_position = tt->getPosition();

        // Check if we can sort of safely fire a nuke/EMP. The target must be
        // clear of friendlies/neutrals.
        const float safety_radius = 1100.0f;
        if (glm::length2(target_position - ot->getPosition()) < safety_radius * safety_radius)
            return std::numeric_limits<float>::infinity();

        // TODO: This is mostly duplicated code.
        for (auto entity : sp::CollisionSystem::queryArea(tt->getPosition() - glm::vec2(safety_radius, safety_radius), tt->getPosition() + glm::vec2(safety_radius, safety_radius)))
        {
            if (Faction::getRelation(owner, entity) != FactionRelation::Enemy
                && entity.hasComponent<Hull>()
                && (entity.hasComponent<DockingBay>() || entity.getComponent<DockingPort>()))
            {
                const float entity_radius = getEntityRadius(entity);
                auto et = entity.getComponent<sp::Transform>();
                if (et && entity_radius > 0.0f && glm::length(et->getPosition() - ot->getPosition()) < safety_radius - entity_radius)
                    return std::numeric_limits<float>::infinity();
            }
        }
    }

    // Use the general weapon tube targeting to get the final firing solution.
    return MissileSystem::calculateFiringSolution(owner, mount, target);
}

sp::ecs::Entity ShipAI::findBestMissileRestockTarget(glm::vec2 position, float radius)
{
    // If we don't exist, exit early.
    auto owner_transform = owner.getComponent<sp::Transform>();
    if (!owner_transform) return {};

    // If we can't dock with anything, exit early.
    auto port = owner.getComponent<DockingPort>();
    if (!port) return {};

    // Initialize scoring.
    sp::ecs::Entity target;
    float target_score = 0.0f;
    auto owner_position = owner_transform->getPosition();

    // Check each object within the given radius. If it's friendly, we can dock
    // to it, and it can restock our missiles, then select it.
    for (auto [entity, dockingbay, transform, impulse] : sp::ecs::Query<DockingBay, sp::Transform, ImpulseEngine>())
    {
        // TODO: Allow docking with neutrals who'll restock us.
        if (Faction::getRelation(owner, entity) != FactionRelation::Friendly)
            continue;

        // Skip if we can't dock with the target, or if it won't supply us.
        if (port->canDockOn(dockingbay) == DockingStyle::None
            || !(dockingbay.flags & DockingBay::RestockMissiles)
        ) continue;

        // Calculate positional factors.
        auto position_difference = transform.getPosition() - owner_position;
        const float distance = glm::length(position_difference);
        const float angle_difference = angleDifference(owner_transform->getRotation(), vec2ToAngle(position_difference));
        // TODO: Move to optional query
        auto thrusters = owner.getComponent<ManeuveringThrusters>();

        // Calculate score.
        float score = -distance - std::abs(angle_difference / (thrusters ? thrusters->speed : 10.0f) * impulse.max_speed_forward) * 1.5f;

        // Prioritize stations (no propulsion) over ships.
        if (entity.hasComponent<ImpulseEngine>()) score -= 5000.0f;

        if (score == std::numeric_limits<float>::min()) continue;
        if (!target || score > target_score)
        {
            target = entity;
            target_score = score;
        }
    }

    return target;
}
