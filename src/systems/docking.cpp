#include "systems/docking.h"
#include "ecs/query.h"
#include "logging.h"
#include "multiplayer_server.h"
#include "vectorUtils.h"

#include "components/ai.h"
#include "components/collision.h"
#include "components/coolant.h"
#include "components/dockingbaysystem.h"
#include "components/hull.h"
#include "components/impulse.h"
#include "components/jumpdrive.h"
#include "components/maneuveringthrusters.h"
#include "components/missiletubes.h"
#include "components/pickup.h"
#include "components/probe.h"
#include "components/reactor.h"
#include "components/reactor.h"
#include "components/warpdrive.h"

// Compute the angle a docking ship should face so that reversing moves it
// toward the nearest edge of the target station.
static float dockingApproachAngle(sp::ecs::Entity ship, sp::ecs::Entity station)
{
    auto ship_transform = ship.getComponent<sp::Transform>();
    auto station_transform = station.getComponent<sp::Transform>();
    if (!ship_transform || !station_transform) return 0.0f;

    return vec2ToAngle(ship_transform->getPosition() - station_transform->getPosition());
}

DockingSystem::DockingSystem()
{
    sp::CollisionSystem::addHandler(this);
}

void DockingSystem::update(float delta)
{
    if (!game_server.isAlive()) return;

    for (auto [entity, docking_port, transform] : sp::ecs::Query<DockingPort, sp::ecs::optional<sp::Transform>>())
    {
        sp::Transform* target_transform;
        switch (docking_port.state)
        {
        case DockingPort::State::NotDocking:
            // If we aren't docking then we don't need to be here.
            break;
        case DockingPort::State::Docking:
            if (!docking_port.target || !(target_transform = docking_port.target.getComponent<sp::Transform>()))
            {
                // Since 185665d, upstream stops propulsion if the docking target
                // is no longer.
                abortDock(entity);
            }
            else
            {
                auto thrusters = entity.getComponent<ManeuveringThrusters>();
                if (thrusters)
                    thrusters->target = dockingApproachAngle(entity, docking_port.target);

                if (auto engine = entity.getComponent<ImpulseEngine>())
                {
                    // If aligned to dock, full reverse. Otherwise, full stop.
                    if (thrusters && fabs(angleDifference(thrusters->target, transform->getRotation())) < 10.0f)
                        engine->request = -1.0f;
                    else engine->request = 0.0f;
                }
                // Otherwise, uh, good luck. Hope someone can tow you.

                // If warping, exit warp.
                if (auto warp = entity.getComponent<WarpDrive>())
                    warp->request = 0;
            }

            break;
        case DockingPort::State::Docked:
            auto& carrier_entity = docking_port.target;

            // If we're internally docked and our bay was destroyed, we were
            // also destroyed.
            if (!carrier_entity || !(target_transform = carrier_entity.getComponent<sp::Transform>()))
            {
                docking_port.state = DockingPort::State::NotDocking;
                if (!transform) entity.destroy();
            }
            else
            {
                // Manage our position if we're externally docked, indicated by our
                // ship still having a Transform.
                if (transform)
                {
                    transform->setPosition(target_transform->getPosition() + toDVec2(rotateVec2(docking_port.docked_offset, target_transform->getRotation())));
                    transform->setRotation(static_cast<float>(vec2ToAngle(transform->getPosition() - target_transform->getPosition())));
                    if (auto thrusters = entity.getComponent<ManeuveringThrusters>()) thrusters->stop();
                }

                // If the carrier has a DockingBay, deal with berths.
                if (auto bay = carrier_entity.getComponent<DockingBay>())
                {
                    float bay_effectiveness = 1.0f;
                    if (auto dbs = carrier_entity.getComponent<DockingBaySystem>())
                        bay_effectiveness = dbs->getSystemEffectiveness();

                    // Determine whether we're in a docking bay berth.
                    DockingBay::Berth my_berth;
                    bool is_berthed = false;

                    for (auto berth : bay->berths)
                    {
                        if (berth.docked_entity == entity)
                        {
                            my_berth = berth;
                            is_berthed = true;
                        }
                    }

                    // Check if what we're docked to allows hull repairs, and if
                    // so, do it.
                    if (bay->flags & DockingBay::Repair)
                    {
                        auto hull = entity.getComponent<Hull>();
                        if (hull && hull->current < hull->max)
                        {
                            hull->current += delta;
                            if (hull->current > hull->max)
                                hull->current = hull->max;
                        }
                    }
                    // Otherwise, determine whether we're in a docking bay
                    // repair berth set to repair us, and use that if so.
                    else if (is_berthed && my_berth.type == DockingBay::Berth::Type::Repair)
                    {
                        auto my_reactor = carrier_entity.getComponent<Reactor>();
                        auto docked_hull = entity.getComponent<Hull>();
                        if (!docked_hull) continue;
                        const float energy_transfer = my_berth.transfer_rate * delta * bay_effectiveness;

                        // Repair hull, returning any remaining energy.
                        auto repair_hull = [&](float& transfer_remaining)
                        {
                            if (transfer_remaining <= 0.0f) return;

                            if (docked_hull->current < docked_hull->max)
                            {
                                float amount_repaired = std::min(transfer_remaining, docked_hull->max - docked_hull->current);
                                if (my_reactor && !my_reactor->useEnergy(amount_repaired)) return;

                                transfer_remaining = std::max(0.0f, transfer_remaining - amount_repaired);
                                docked_hull->current = std::min(docked_hull->max, docked_hull->current + amount_repaired);
                            }
                        };

                        // Repair systems, returning any remaining energy.
                        auto repair_systems = [&, docked_entity = entity](float& transfer_remaining)
                        {
                            if (transfer_remaining <= 0.0f) return;

                            for (auto i = 0; i < static_cast<int>(ShipSystem::Type::COUNT); i++)
                            {
                                if (transfer_remaining <= 0.0f) break;

                                if (auto docked_sys = ShipSystem::get(docked_entity, static_cast<ShipSystem::Type>(i)))
                                {
                                    if (docked_sys->health < docked_sys->health_max)
                                    {
                                        float amount_repaired = std::min(transfer_remaining, docked_sys->health_max - docked_sys->health);

                                        if (my_reactor && !my_reactor->useEnergy(amount_repaired)) continue;

                                        transfer_remaining = std::max(0.0f, transfer_remaining - amount_repaired);
                                        docked_sys->health = std::min(docked_sys->health_max, docked_sys->health + amount_repaired);
                                    }
                                }
                            }
                        };

                        // The configured direction determines whether to repair
                        // the berthed ship's hull first (ToDocked) or systems
                        // first (ToCarrier).
                        float transfer_remaining = energy_transfer;

                        if (my_berth.transfer_direction == DockingBay::Berth::TransferDirection::ToDocked)
                        {
                            repair_hull(transfer_remaining);
                            repair_systems(transfer_remaining);
                        }
                        else if (my_berth.transfer_direction == DockingBay::Berth::TransferDirection::ToCarrier)
                        {
                            repair_systems(transfer_remaining);
                            repair_hull(transfer_remaining);
                        }
                    }

                    // Use DockingBay flag for energy transfer if set.
                    // This should override energy docking bay berth behavior.
                    if (bay->flags & DockingBay::ShareEnergy)
                    {
                        auto docked_reactor = entity.getComponent<Reactor>();
                        if (docked_reactor)
                        {
                            auto carrier_reactor = carrier_entity.getComponent<Reactor>();
                            // Derive a base energy request rate from the player
                            // ship's maximum energy capacity.
                            float energy_request = std::max(0.0f, std::min(delta * 10.0f, docked_reactor->max_energy - docked_reactor->energy));

                            // If we're docked with a shipTemplateBasedObject,
                            // and that object is set to share its energy with
                            // docked ships, transfer energy from the mothership
                            // to docked ships until the mothership runs out of
                            // energy or the docked ship doesn't require any.
                            if (energy_request > 0.0f && (!carrier_reactor || carrier_reactor->useEnergy(energy_request)))
                                docked_reactor->energy += energy_request;
                        }
                    }
                    // Otherwise, determine whether we're in a docking bay
                    // energy berth set to transfer energy and use that if so.
                    else if (is_berthed && my_berth.type == DockingBay::Berth::Type::Energy)
                    {
                        auto my_reactor = carrier_entity.getComponent<Reactor>();
                        auto docked_reactor = entity.getComponent<Reactor>();
                        auto docked_pickup = entity.getComponent<PickupCallback>();
                        if (!my_reactor && !docked_reactor) continue;
                        float energy_transfer = my_berth.transfer_rate * delta * bay_effectiveness;

                        // Transfer energy in the configured direction if both:
                        // - the recipient has a reactor or is a pickup entity
                        // - the sender has energy
                        // Treat reactorless non-pickup recipients as if they
                        // have no energy. The berth's transfer_rate is in
                        // energy/sec.
                        if (my_berth.transfer_direction == DockingBay::Berth::TransferDirection::ToDocked)
                        {
                            if (!my_reactor) continue;

                            bool transferred = false;
                            if (docked_reactor)
                            {
                                if (docked_reactor->energy >= docked_reactor->max_energy) continue;
                                if (!my_reactor->useEnergy(energy_transfer)) continue;
                                docked_reactor->energy = std::min(docked_reactor->max_energy, docked_reactor->energy + energy_transfer);
                                transferred = true;
                            }
                            else if (docked_pickup)
                            {
                                if (!my_reactor->useEnergy(energy_transfer)) continue;
                                docked_pickup->give_energy += energy_transfer;
                                transferred = true;
                            }

                            if (transferred)
                                if (auto dbs = carrier_entity.getComponent<DockingBaySystem>())
                                    dbs->addHeat(energy_transfer * 0.01f);
                        }
                        else if (my_reactor && my_berth.transfer_direction == DockingBay::Berth::TransferDirection::ToCarrier)
                        {
                            if (my_reactor->energy >= my_reactor->max_energy) continue;

                            bool can_transfer = false;
                            if (docked_reactor)
                            {
                                if (!docked_reactor->useEnergy(energy_transfer)) continue;
                                can_transfer = true;
                            }
                            else if (docked_pickup)
                            {
                                if (docked_pickup->give_energy <= 0) continue;
                                energy_transfer = std::min(docked_pickup->give_energy, energy_transfer);
                                docked_pickup->give_energy -= energy_transfer;
                                can_transfer = true;
                            }

                            if (can_transfer)
                            {
                                my_reactor->energy = std::min(my_reactor->max_energy, my_reactor->energy + energy_transfer);
                                if (auto dbs = carrier_entity.getComponent<DockingBaySystem>())
                                    dbs->addHeat(energy_transfer * 0.01f);
                            }
                        }
                    }

                    if (is_berthed && my_berth.type == DockingBay::Berth::Type::Thermal)
                    {
                        auto my_coolant = carrier_entity.getComponent<Coolant>();
                        auto docked_coolant = entity.getComponent<Coolant>();
                        if (!my_coolant && !docked_coolant) continue;
                        const float heat_transfer = my_berth.transfer_rate * delta * bay_effectiveness;

                        // Extract heat from source entity's systems, and return
                        // the amount actually extracted.
                        auto extract_heat = [&](sp::ecs::Entity source_entity, Coolant* source_coolant) -> float
                        {
                            if (!source_coolant) return 0.0f;

                            float remaining = heat_transfer;
                            for (auto i = 0; i < static_cast<int>(ShipSystem::Type::COUNT); i++)
                            {
                                if (remaining <= 0.0f) break;
                                if (auto src_sys = ShipSystem::get(source_entity, static_cast<ShipSystem::Type>(i)))
                                {
                                    if (src_sys->heat_level > 0.0f)
                                    {
                                        float taken = std::min(remaining, src_sys->heat_level);
                                        remaining = std::max(0.0f, remaining - taken);
                                        src_sys->heat_level = std::max(0.0f, src_sys->heat_level - taken);
                                    }
                                }
                            }
                            return heat_transfer - remaining;
                        };

                        // Distribute extracted heat evenly across the
                        // destination entity's systems.
                        auto distribute_heat = [&](sp::ecs::Entity destination_entity, Coolant* destination_coolant, float amount)
                        {
                            if (!destination_coolant || amount <= 0.0f) return;

                            float system_count = 0.0f;
                            for (auto i = 0; i < static_cast<int>(ShipSystem::Type::COUNT); i++)
                            {
                                if (ShipSystem::get(destination_entity, static_cast<ShipSystem::Type>(i)))
                                    system_count++;
                            }
                            if (system_count <= 0.0f) return;

                            float per_system = amount / system_count;
                            for (auto i = 0; i < static_cast<int>(ShipSystem::Type::COUNT); i++)
                            {
                                if (auto dst_sys = ShipSystem::get(destination_entity, static_cast<ShipSystem::Type>(i)))
                                    dst_sys->addHeat(per_system);
                            }
                        };

                        if (my_berth.transfer_direction == DockingBay::Berth::TransferDirection::ToDocked)
                        {
                            float extracted = extract_heat(carrier_entity, my_coolant);
                            distribute_heat(entity, docked_coolant, extracted);
                        }
                        else if (my_berth.transfer_direction == DockingBay::Berth::TransferDirection::ToCarrier)
                        {
                            float extracted = extract_heat(entity, docked_coolant);
                            // If the carrier has a DockingBaySystem, route all
                            // vented heat into it rather than spreading it across
                            // all carrier systems.
                            if (auto dbs = carrier_entity.getComponent<DockingBaySystem>())
                                dbs->addHeat(extracted);
                            else
                                distribute_heat(carrier_entity, my_coolant, extracted);
                        }
                    }

                    // Use DockingBay flag for scan probe restocking if set.
                    // This should override supply docking bay berth behavior.
                    if (bay->flags & DockingBay::RestockProbes)
                    {
                        if (auto spl = entity.getComponent<ScanProbeLauncher>())
                        {
                            if (spl->stock < spl->max)
                            {
                                spl->recharge += delta;

                                if (spl->recharge > spl->charge_time)
                                {
                                    spl->stock += 1;
                                    spl->recharge = 0.0f;
                                }
                            }
                        }
                    }
                    /*
                    // Otherwise, determine whether we're in a docking bay
                    // supply berth and use that if so.
                    else if (is_berthed && my_berth.type == DockingBay::Berth::Type::Supply)
                    {
                        // Don't do anything, docking bay screen/API handles this.
                    }
                    */

                    // Use DockingBay flag for missile restocking if set.
                    // This should override supply docking bay berth behavior.
                    if (docking_port.auto_reload_missiles && (bay->flags & DockingBay::RestockMissiles))
                    {
                        if (auto tubes = entity.getComponent<MissileTubes>())
                        {
                            bool needs_missile = false;
                            for (int n = 0; n < MissileWeaponDataRegistry::instance().getTypeCount(); n++)
                            {
                                if (tubes->storage[n] < tubes->storage_max[n])
                                {
                                    if (docking_port.auto_reload_missile_delay <= 0.0f)
                                    {
                                        tubes->storage[n] += 1;
                                        docking_port.auto_reload_missile_delay = docking_port.auto_reload_missile_time;
                                        break;
                                    }
                                    else needs_missile = true;
                                }
                            }

                            if (needs_missile)
                                docking_port.auto_reload_missile_delay -= delta;
                        }
                    }
                    // Otherwise, determine whether we're in a docking bay
                    // supply berth and use that if so.
                    else if (is_berthed && my_berth.type == DockingBay::Berth::Type::Supply)
                    {
                        // Don't do anything, docking bay screen/API handles this.
                    }
                }
            }

            // Reset propulsion.
            if (auto engine = entity.getComponent<ImpulseEngine>())
            {
                engine->request = 0.0f;
                engine->actual = 0.0f;
            }
            if (auto warp = entity.getComponent<WarpDrive>())
            {
                warp->request = 0;
                warp->current = 0.0f;
            }

            break;
        }
    }

    // Process in-progress berth moves.
    for (auto [carrier, bay] : sp::ecs::Query<DockingBay>())
    {
        float bay_effectiveness = 1.0f;
        if (auto dbs = carrier.getComponent<DockingBaySystem>())
            bay_effectiveness = dbs->getSystemEffectiveness();

        for (size_t i = 0; i < bay.berths.size(); i++)
        {
            auto& berth = bay.berths[i];

            // Check if this berth has an entity moving to another berth.
            if (berth.move_target_berth >= 0
                && berth.move_target_berth < static_cast<int>(bay.berths.size()))
            {
                auto& target_berth = bay.berths[berth.move_target_berth];

                // Validate target berth is still empty.
                if (target_berth.docked_entity && target_berth.docked_entity != sp::ecs::Entity())
                {
                    // Target berth occupied, cancel move.
                    berth.move_target_berth = -1;
                    berth.move_progress = 0.0f;
                    target_berth.move_progress = 0.0f;
                    continue;
                }

                // Update progress.
                berth.move_progress += delta * bay_effectiveness;
                target_berth.move_progress += delta * bay_effectiveness;

                // Check if move completed.
                if (berth.move_progress >= berth.move_time)
                {
                    // Complete the move.
                    target_berth.docked_entity = berth.docked_entity;
                    berth.docked_entity = sp::ecs::Entity();
                    berth.move_target_berth = -1;
                    berth.move_progress = 0.0f;
                    target_berth.move_progress = 0.0f;
                }
            }
        }
    }
}

bool DockingSystem::moveEntityToInternalBay(sp::ecs::Entity entity, sp::ecs::Entity carrier, int berth_index)
{
    auto bay = carrier.getComponent<DockingBay>();
    if (!bay) return false;

    auto port = entity.getComponent<DockingPort>();
    if (!port) return false;
    if (port->canDockOn(*bay) != DockingStyle::Internal) return false;

    port->state = DockingPort::State::Docked;
    port->target = carrier;

    // Remove Transform from internally docked entities.
    if (entity.hasComponent<sp::Transform>())
        entity.removeComponent<sp::Transform>();

    // Programmatically assign to an internal berth, unless overridden.
    if (berth_index >= 0)
        return assignInternalEntityToBerth(entity, berth_index);

    assignInternalEntityToBerth(entity);
    return true;
}

bool DockingSystem::assignInternalEntityToBerth(sp::ecs::Entity entity)
{
    auto port = entity.getComponent<DockingPort>();
    if (!port) return false;

    auto carrier = port->target;
    auto bay = carrier.getComponent<DockingBay>();
    if (!bay || !(port->canDockOn(*bay) == DockingStyle::Internal) || bay->berths.empty())
        return false;

    // Find first empty berth (not occupied and not receiving a ship).
    for (auto& berth : bay->berths)
    {
        if (berth.docked_entity == sp::ecs::Entity() && berth.move_progress <= 0.0f)
        {
            berth.docked_entity = entity;
            return true;
        }
    }

    // If no empty berth was found, don't dock.
    LOG(Debug, "[docking] No empty berth available for ", entity.toString(), ", undocking.");
    requestUndock(entity);
    port->state = DockingPort::State::NotDocking;

    // If the docking ship is AI-controlled, revert to roaming if denied docking.
    // Should this revert to defending the carrier instead?
    // Should AIs roaming for supplies ignore carriers with no unoccupied
    // berths?
    if (auto ai = entity.getComponent<AIController>()) ai->orders = AIOrder::Roaming;

    return false;
}

bool DockingSystem::assignInternalEntityToBerth(sp::ecs::Entity entity, DockingBay::Berth::Type berth_type)
{
    auto port = entity.getComponent<DockingPort>();
    if (!port || !port->target) return false;

    auto carrier = port->target;
    auto bay = carrier.getComponent<DockingBay>();
    if (!bay || !(port->canDockOn(*bay) == DockingStyle::Internal) || bay->berths.empty()) return false;

    // Find which berth currently contains this entity (if any).
    int origin_berth_index = -1;
    for (size_t i = 0; i < bay->berths.size(); i++)
    {
        if (bay->berths[i].docked_entity == entity)
        {
            origin_berth_index = static_cast<int>(i);
            break;
        }
    }

    // Find an empty berth of the requested type (not occupied and not receiving
    // a ship).
    for (size_t i = 0; i < bay->berths.size(); i++)
    {
        auto& berth = bay->berths[i];
        if (berth.type == berth_type && !berth.docked_entity && berth.move_progress <= 0.0f)
        {
            // If entity is already in a berth and it's a different berth, initiate move
            if (origin_berth_index >= 0 && origin_berth_index != static_cast<int>(i))
            {
                auto& origin_berth = bay->berths[origin_berth_index];
                origin_berth.move_target_berth = static_cast<int>(i);
                origin_berth.move_progress = 0.0f;
            }
            // If entity not in any berth, assign directly (instant)
            else if (origin_berth_index == -1)
            {
                berth.docked_entity = entity;
            }
            // If already in this berth, no-op but return success
            return true;
        }
    }

    return false;
}

bool DockingSystem::assignInternalEntityToBerth(sp::ecs::Entity entity, int index)
{
    auto port = entity.getComponent<DockingPort>();
    if (!port || !port->target) return false;

    auto carrier = port->target;
    auto bay = carrier.getComponent<DockingBay>();
    if (!bay || !(port->canDockOn(*bay) == DockingStyle::Internal) || bay->berths.empty() || index < 0 || index >= int(bay->berths.size())) return false;

    auto& target_berth = bay->berths[index];

    // If the target berth is occupied by a different entity or receiving a
    // ship, we can't assign it.
    if (target_berth.docked_entity && target_berth.docked_entity != entity) return false;
    if (target_berth.move_progress > 0.0f) return false;

    // Find which berth currently contains this entity (if any).
    int origin_berth_index = -1;
    for (size_t i = 0; i < bay->berths.size(); i++)
    {
        if (bay->berths[i].docked_entity == entity)
        {
            origin_berth_index = static_cast<int>(i);
            break;
        }
    }

    // If entity not found in any berth, assign directly (instant, not a move).
    if (origin_berth_index == -1)
    {
        target_berth.docked_entity = entity;
        return true;
    }

    // If assigning to same berth, no-op.
    if (origin_berth_index == index) return true;

    // Otherwise, it's a move between berths. Initiate progress tracking.
    auto& origin_berth = bay->berths[origin_berth_index];
    origin_berth.move_target_berth = index;
    origin_berth.move_progress = 0.0f;

    return true;
}

void DockingSystem::assignInternalEntitiesToBerths(std::vector<sp::ecs::Entity> entities, sp::ecs::Entity carrier)
{
    auto bay = carrier.getComponent<DockingBay>();
    if (!bay || bay->berths.empty()) return;

    for (auto& entity : entities)
    {
        auto port = entity.getComponent<DockingPort>();
        if (!port || !(port->canDockOn(*bay) == DockingStyle::Internal)) continue;

        // First, clear entity from any berth it's currently in.
        for (auto& berth : bay->berths)
        {
            if (berth.docked_entity == entity)
                berth.docked_entity = sp::ecs::Entity();
        }

        // Try assignomg it to an empty berth (not occupied or receiving a ship)
        bool was_assigned = false;
        for (auto& berth : bay->berths)
        {
            if (!berth.docked_entity && berth.move_progress <= 0.0f)
            {
                berth.docked_entity = entity;
                was_assigned = true;
                break;
            }
        }

        if (!was_assigned)
        {
            LOG(Debug, "[docking] More ships than berths, undocking.");
            if (port->target == carrier) requestUndock(entity);
        }
    }
}

bool DockingSystem::cancelInternalEntityMove(sp::ecs::Entity entity)
{
    auto port = entity.getComponent<DockingPort>();
    if (!port || !port->target) return false;

    auto carrier = port->target;
    auto bay = carrier.getComponent<DockingBay>();
    if (!bay) return false;

    // Find the berth that has this entity and is in the middle of a move.
    for (size_t i = 0; i < bay->berths.size(); i++)
    {
        auto& berth = bay->berths[i];
        if (berth.docked_entity == entity && berth.move_target_berth >= 0)
        {
            // Reset target berth's progress before cancelling.
            if (berth.move_target_berth < static_cast<int>(bay->berths.size()))
                bay->berths[berth.move_target_berth].move_progress = 0.0f;

            berth.move_target_berth = -1;
            berth.move_progress = 0.0f;
            return true;
        }
    }
    return false;
}

bool DockingSystem::canStartDocking(sp::ecs::Entity entity)
{
    auto port = entity.getComponent<DockingPort>();
    if (!port) return false;
    if (port->state != DockingPort::State::NotDocking) return false;

    auto warp = entity.getComponent<WarpDrive>();
    if (warp && warp->current > 0.0f) return false;

    auto jump = entity.getComponent<JumpDrive>();
    if (jump && jump->delay > 0.0f) return false;

    return true;
}

void DockingSystem::collision(sp::ecs::Entity carried, sp::ecs::Entity carrier, float force)
{
    auto port = carried.getComponent<DockingPort>();
    if (port
        && port->state == DockingPort::State::Docking
        && port->target == carrier
    ) {
        auto position = carried.getComponent<sp::Transform>();
        auto other_position = carrier.getComponent<sp::Transform>();
        auto thrusters = carried.getComponent<ManeuveringThrusters>();

        if (position
            && other_position
            && thrusters
            && fabs(angleDifference(thrusters->target, position->getRotation())) < 10.0f
        ) {
            port->state = DockingPort::State::Docked;
            port->docked_offset = rotateVec2(
                position->getPosition() - other_position->getPosition(),
                -other_position->getRotation()
            );

            float length = glm::length(port->docked_offset);
            if (length > 0.0f)
                port->docked_offset = port->docked_offset / length * (length + 2.0f);

            if (auto bay = carrier.getComponent<DockingBay>())
            {
                if (port->canDockOn(*bay) == DockingStyle::Internal)
                {
                    carried.removeComponent<sp::Transform>();
                    assignInternalEntityToBerth(carried);
                }
            }
        }
    }
}

void DockingSystem::requestDock(sp::ecs::Entity entity, sp::ecs::Entity target)
{
    if (!target || target == entity) return;

    if (!canStartDocking(entity)) return;

    auto docking_port = entity.getComponent<DockingPort>();
    if (!docking_port || docking_port->state != DockingPort::State::NotDocking) return;

    auto bay = target.getComponent<DockingBay>();
    if (!bay || docking_port->canDockOn(*bay) == DockingStyle::None) return;

    auto position = entity.getComponent<sp::Transform>();
    if (!position) return;

    auto target_position = target.getComponent<sp::Transform>();
    if (!target_position) return;

    auto target_physics = target.getComponent<sp::Physics>();
    if (!target_physics) return;

    if (glm::length(position->getPosition() - target_position->getPosition()) > 1000.0f + std::max(target_physics->getSize().x, target_physics->getSize().y))
        return;

    docking_port->state = DockingPort::State::Docking;
    docking_port->target = target;

    // Exit warp.
    if (auto warp = entity.getComponent<WarpDrive>()) warp->request = 0;
}

void DockingSystem::requestUndock(sp::ecs::Entity entity)
{
    auto docking_port = entity.getComponent<DockingPort>();
    if (!docking_port || docking_port->state != DockingPort::State::Docked) return;

    if (!entity.hasComponent<sp::Transform>())
    {
        auto target_transform = docking_port->target.getComponent<sp::Transform>();
        if (!target_transform) return;

        auto& t = entity.addComponent<sp::Transform>();
        t.setPosition(target_transform->getPosition() + toDVec2(rotateVec2(docking_port->docked_offset, target_transform->getRotation())));
        t.setRotation(target_transform->getRotation() + vec2ToAngle(docking_port->docked_offset));

        // Prevent AIController ships previously ordered to dock from
        // immediately redocking after undocking.
        if (auto ai = entity.getComponent<AIController>())
            if (ai->orders == AIOrder::Dock) ai->orders = AIOrder::Roaming;
    }

    // Reset propulsion systems upon undock.
    docking_port->state = DockingPort::State::NotDocking;
    if (auto thrusters = entity.getComponent<ManeuveringThrusters>()) thrusters->stop();
    if (auto warp = entity.getComponent<WarpDrive>()) warp->request = 0;
    if (auto impulse = entity.getComponent<ImpulseEngine>()) impulse->request = 0.5f;

    if (auto bay = docking_port->target.getComponent<DockingBay>())
    {
        for (size_t i = 0; i < bay->berths.size(); i++)
        {
            auto& berth = bay->berths[i];
            if (berth.docked_entity == entity)
            {
                berth.docked_entity = sp::ecs::Entity();

                // Cancel any pending move from this berth. Reset target berth's
                // progress before cancelling.
                if (berth.move_target_berth >= 0 && berth.move_target_berth < static_cast<int>(bay->berths.size()))
                    bay->berths[berth.move_target_berth].move_progress = 0.0f;

                berth.move_target_berth = -1;
                berth.move_progress = 0.0f;
            }
        }
    }
}

void DockingSystem::abortDock(sp::ecs::Entity entity)
{
    auto docking_port = entity.getComponent<DockingPort>();
    if (!docking_port || docking_port->state != DockingPort::State::Docking) return;

    // Reset propulsion systems upon abort.
    docking_port->state = DockingPort::State::NotDocking;
    if (auto impulse = entity.getComponent<ImpulseEngine>()) impulse->request = 0.0f;
    if (auto warp = entity.getComponent<WarpDrive>()) warp->request = 0;
    if (auto thrusters = entity.getComponent<ManeuveringThrusters>()) thrusters->stop();
}
