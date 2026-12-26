#include "beamweapon.h"
#include "multiplayer_server.h"
#include "ecs/query.h"
#include "main.h"
#include "textureManager.h"
#include "tween.h"
#include "random.h"
#include "playerInfo.h"
#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include "shaderRegistry.h"
#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/renderTarget.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "components/beamweapon.h"
#include "components/beamWeaponTarget.h"
#include "components/collision.h"
#include "components/coolant.h"
#include "components/docking.h"
#include "components/faction.h"
#include "components/hull.h"
#include "components/mounts.h"
#include "components/reactor.h"
#include "components/scanning.h"
#include "components/sfx.h"
#include "components/shields.h"
#include "components/target.h"
#include "components/warpdrive.h"

#include "menus/luaConsole.h"

void BeamWeaponSystem::update(float delta)
{
    // Run on server only.
    if (!game_server.isAlive()) return;
    // Run only if not paused.
    if (delta <= 0.0f) return;

    for (auto [entity, beamsys, mounts, transform, reactor, docking_port, warp] : sp::ecs::Query<BeamWeaponSys, Mounts, sp::Transform, sp::ecs::optional<Reactor>, sp::ecs::optional<DockingPort>, sp::ecs::optional<WarpDrive>>())
    {
        sp::ecs::Entity target_entity;

        // Use BeamWeaponTarget if available, or legacy generic Target if not.
        if (auto bt = entity.getComponent<BeamWeaponTarget>())
            target_entity = bt->entity;
        else if (auto t = entity.getComponent<Target>())
            target_entity = t->entity;
        if (auto hull = target_entity.getComponent<Hull>())
            if (!hull->targetable) target_entity = {};

        // An unscanned target's faction is unknown, so beam weapons should
        // fire on it regardless of faction. Scanned targets are fired on only
        // when they aren't friendly.
        bool target_not_scanned = false;
        if (auto target_scanstate = target_entity.getComponent<ScanState>())
            target_not_scanned = target_scanstate->getStateFor(entity) == ScanState::State::NotScanned;

        for (auto& mount : mounts.mounts)
        {
            if (mount.type != MountType::BeamWeapon) continue;

            if (mount.cooldown > 0.0f)
            {
                mount.cooldown -= delta * beamsys.getSystemEffectiveness();
                // Replicate the mount so clients see the cooldown counting down.
                mounts.mounts_dirty = true;
            }
            if (!target_entity) continue;
            if (!beamsys.is_firing_enabled) continue;

            // Check on beam weapons only if the beams have a range, are cooled
            // down, or have a turret arc, and if we aren't warping, docking, or
            // paused, and if we have a target that's either unscanned or
            // non-Friendly.
            if (mount.range > 0.0f
                && (target_not_scanned || Faction::getRelation(entity, target_entity) != FactionRelation::Friendly)
                && delta > 0.0f
                && (!warp || warp->current == 0.0f)
                && (!docking_port || docking_port->state == DockingPort::State::NotDocking)
            ) {
                if (auto target_transform = target_entity.getComponent<sp::Transform>())
                {
                    // Get the angle to the target.
                    auto diff = target_transform->getPosition() - (transform.getPosition() + rotateVec2(glm::vec2(mount.position.x, mount.position.y), transform.getRotation()));
                    float distance = glm::length(diff);

                    if (auto physics = target_entity.getComponent<sp::Physics>())
                        distance -= std::max(physics->getSize().x, physics->getSize().y);

                    // We also only care if the target is within no more than
                    // its range * 1.3, which is when we want to start rotating
                    // the turret.
                    if (distance < mount.range * 1.3f)
                    {
                        float angle = vec2ToAngle(diff);
                        float angle_diff = angleDifference(mount.direction + transform.getRotation(), angle);

                        if (mount.turret_arc > 0)
                        {
                            const float rotation_rate = mount.turret_rotation_rate * beamsys.getSystemEffectiveness();
                            if (rotation_rate > 0)
                            {
                                mount.direction = mount.rotateMountTurretToward(
                                    mount.direction,
                                    transform.getRotation(),
                                    angle,
                                    mount.turret_direction,
                                    mount.turret_arc,
                                    rotation_rate
                                );
                            }
                        }

                        // If the target is in the beam's arc and range, the
                        // beam has cooled down, and the beam can consume enough
                        // energy to fire ...
                        if (distance < mount.range && mount.cooldown <= 0.0f
                            && fabsf(angle_diff) < mount.arc * 0.5f
                            && (!reactor || reactor->useEnergy(mount.energy_per_beam_fire)))
                        {
                            // ... add heat to the beam and zap the target.
                            if (game_server && entity.hasComponent<Coolant>())
                                beamsys.addHeat(mount.heat_per_beam_fire);

                            // When we fire a beam, and we hit an enemy, check
                            // if we are not scanned yet, if we are not, and we
                            // hit something that we know is an enemy or
                            // friendly, we now know if this ship is an enemy or
                            // friend.
                            Faction::didAnOffensiveAction(entity);

                            // Reset beam's cycle time.
                            mount.cooldown = mount.cycle_time;

                            // Get the angle of the beam strike to draw its
                            // effect.
                            auto hit_location = target_transform->getPosition();
                            auto r = 100.0f;
                            if (auto physics = target_entity.getComponent<sp::Physics>())
                            {
                                hit_location -= glm::normalize(target_transform->getPosition() - transform.getPosition()) * physics->getSize().x;
                                r = physics->getSize().x;
                            }

                            // Create and configure the BeamEffect entity.
                            auto e = sp::ecs::Entity::create();
                            e.addComponent<sp::Transform>(transform);
                            auto& be = e.addComponent<BeamEffect>();
                            be.source = entity;
                            be.target = target_entity;
                            be.source_offset = mount.position;
                            be.target_location = hit_location;
                            be.beam_texture = mount.texture;
                            be.beam_color = mount.arc_color_fire;
                            auto& sfx = e.addComponent<Sfx>();
                            sfx.sound = "sfx/laser_fire.wav";
                            auto beam_fire_sound_power = (mount.damage / 6.0f);
                            sfx.volume = 50.0f + (beam_fire_sound_power * 75.0f);
                            sfx.pitch = (1.0f / beam_fire_sound_power) + random(-0.1f, 0.1f);
                            {
                                const float r_half = r * 0.5f;
                                auto local_hit_location = hit_location - target_transform->getPosition();
                                be.target_offset = glm::vec3(
                                    local_hit_location.x + random(-r_half, r_half),
                                    local_hit_location.y + random(-r_half, r_half),
                                    random(-r * 0.25f, r * 0.25f)
                                );

                                auto shield = target_entity.getComponent<Shields>();
                                if (shield && shield->active)
                                    be.target_offset = glm::normalize(be.target_offset) * r;
                                else
                                    be.target_offset = glm::normalize(be.target_offset) * random(0.0f, r_half);
                                be.hit_normal = glm::normalize(be.target_offset);
                            }

                            // Deal damage.
                            DamageInfo info(entity, mount.damage_type, hit_location);
                            info.frequency = beamsys.frequency;
                            info.system_target = beamsys.system_target;
                            DamageSystem::applyDamage(target_entity, mount.damage, info);

                            // Fire the mount callback if present.
                            if (mount.on_mount_fire)
                                LuaConsole::checkResult(mount.on_mount_fire.call<void>(entity, e));

                            // Update mount.
                            mounts.mounts_dirty = true;
                        }
                    }
                }
            }
            // If the beam is turreted and can move, but doesn't have a target,
            // reset it if necessary.
            else if (mount.range > 0.0f
                && mount.turret_arc > 0.0f
                && mount.turret_rotation_rate > 0
            ) mount.direction = mount.resetMountTurret(mount.direction, mount.turret_direction, mount.turret_rotation_rate * beamsys.getSystemEffectiveness());
        }
    }

    // Progress the BeamEffect drawing.
    for (auto [entity, be, transform] : sp::ecs::Query<BeamEffect, sp::Transform>())
    {
        if (be.source)
        {
            if (auto st = be.source.getComponent<sp::Transform>())
                transform.setPosition(st->getPosition() + rotateVec2(glm::vec2(be.source_offset.x, be.source_offset.y), st->getRotation()));
        }

        if (be.target)
        {
            if (auto tt = be.target.getComponent<sp::Transform>())
                be.target_location = tt->getPosition() + glm::vec2(be.target_offset.x, be.target_offset.y);
        }

        be.lifetime -= delta * be.fade_speed;

        if (be.lifetime < 0.0f && game_server) entity.destroy();
    }
}

void BeamWeaponSystem::render3D(sp::ecs::Entity e, sp::Transform& transform, BeamEffect& be)
{
    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
    SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
    if (!device || !commands || !pass) return;
    glm::vec3 startPoint(transform.getPosition().x, transform.getPosition().y, be.source_offset.z);
    glm::vec3 endPoint(be.target_location.x, be.target_location.y, be.target_offset.z);
    const glm::vec3 beamDir = endPoint - startPoint;
    glm::vec3 eyeNormal = glm::cross(ShaderRegistry::getActiveCameraForward(), beamDir);
    if (glm::length2(eyeNormal) < 1e-6f)
        eyeNormal = glm::cross(glm::vec3(0.0f, 0.0f, 1.0f), beamDir);
    if (glm::length2(eyeNormal) < 1e-6f)
        eyeNormal = glm::vec3(1.0f, 0.0f, 0.0f);
    eyeNormal = glm::normalize(eyeNormal);
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("basic");
    auto drawBeamQuad = [&](const glm::vec3 (&quad)[4], const string& texture_name,
        const glm::vec4& color, Gpu3D::Blend blend)
    {
        SDL_GPUTexture* texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;
        if (!stages || !Gpu3D::resolveTexture(device, textureManager.getTexture(texture_name), texture, sampler))
            return;
        struct QuadVert { glm::vec3 position; glm::vec2 uv; };
        const QuadVert vertices[4] = {
            {quad[0], {0, 0}}, {quad[1], {0, 1}}, {quad[2], {1, 1}}, {quad[3], {1, 0}}};
        Gpu3D::pushVertexModel(commands, glm::mat4(1.0f));
        Gpu3D::pushBasic(commands, color);
        Gpu3D::drawQuad(device, stages, vertices, texture, sampler,
            blend, Gpu3D::currentDepthWrite());
    };
    const glm::vec3 beam_quad[4] = {
        startPoint + eyeNormal * 4.0f,
        endPoint + eyeNormal * 4.0f,
        endPoint - eyeNormal * 4.0f,
        startPoint - eyeNormal * 4.0f};
    drawBeamQuad(beam_quad, be.beam_texture,
        glm::vec4(be.lifetime, be.lifetime, be.lifetime, 1.0f), Gpu3D::Blend::Additive);

    if (be.fire_ring)
    {
        glm::vec3 side = glm::cross(be.hit_normal, glm::vec3(0, 0, 1));
        glm::vec3 up = glm::cross(side, be.hit_normal);
        glm::vec3 center(be.target_location.x, be.target_location.y, be.target_offset.z);
        float ring_size = Tween<float>::easeOutCubic(be.lifetime, 1.0, 0.0, 10.0f, 80.0f);
        const glm::vec3 ring_quad[4] = {
            center + side * ring_size + up * ring_size,
            center - side * ring_size + up * ring_size,
            center - side * ring_size - up * ring_size,
            center + side * ring_size - up * ring_size};
        float fire_val = Tween<float>::easeInCubic(be.lifetime, 1.0f, 0.0f, 1.0f, 0.0f);
        drawBeamQuad(ring_quad, "texture/fire_ring.png",
            glm::vec4(fire_val, fire_val, fire_val, fire_val), Gpu3D::Blend::Alpha);
    }
    return;
}

void drawArc(sp::RenderTarget& renderer, glm::vec2 arc_center, float angle0, float arc_angle, float arc_radius, glm::u8vec4 color)
{
    // Initialize variables from the beam's data.
    float beam_arc = arc_angle;
    float beam_range = arc_radius;

    // Set the beam's origin on radar to its relative position on the mesh.
    float outline_thickness = std::min(20.0f, beam_range * 0.2f);
    float beam_arc_curve_length = beam_range * beam_arc / 180.0f * glm::pi<float>();
    outline_thickness = std::min(outline_thickness, beam_arc_curve_length * 0.25f);

    size_t curve_point_count = 0;
    if (outline_thickness > 0.0f)
        curve_point_count = static_cast<size_t>(beam_arc_curve_length / (outline_thickness * 0.9f));

    struct ArcPoint {
        glm::vec2 point;
        glm::vec2 normal; // Direction towards the center.
    };

    //Arc points
    std::vector<ArcPoint> arc_points;
    arc_points.reserve(curve_point_count + 1);

    for (size_t i = 0; i < curve_point_count; i++)
    {
        auto angle = vec2FromAngle(angle0 + i * beam_arc / curve_point_count) * beam_range;
        arc_points.emplace_back(ArcPoint{ arc_center + angle, glm::normalize(angle) });
    }
    {
        auto angle = vec2FromAngle(angle0 + beam_arc) * beam_range;
        arc_points.emplace_back(ArcPoint{ arc_center + angle, glm::normalize(angle) });
    }

    for (size_t n = 0; n < arc_points.size() - 1; n++)
    {
        const auto& p0 = arc_points[n].point;
        const auto& p1 = arc_points[n + 1].point;
        const auto& n0 = arc_points[n].normal;
        const auto& n1 = arc_points[n + 1].normal;
        renderer.drawTexturedQuad("gradient.png",
            p0, p0 - n0 * outline_thickness,
            p1 - n1 * outline_thickness, p1,
            {0.0f, 0.5f}, {1.0f, 0.5f}, {1.0f, 0.5f}, {0.0f, 0.5f},
            color);
    }

    if (beam_arc < 360.f)
    {
        // Arc bounds.
        // We use the left- and right-most edges as lines, going inwards, parallel to the center.
        const auto left_edge = vec2FromAngle(angle0) * beam_range;
        const auto right_edge = vec2FromAngle(angle0 + beam_arc) * beam_range;

        // Compute the half point, always going clockwise from the left edge.
        // This makes sure the algorithm never takes the short road.
        auto halfway_angle = vec2FromAngle(angle0 + beam_arc * 0.5f) * beam_range;
        auto middle = glm::normalize(halfway_angle);

        // Edge vectors.
        const auto left_edge_vector = glm::normalize(left_edge);
        const auto right_edge_vector = glm::normalize(right_edge);

        // Edge normals, inwards.
        auto left_edge_normal = glm::vec2{left_edge_vector.y, -left_edge_vector.x};
        const auto right_edge_normal = glm::vec2{-right_edge_vector.y, right_edge_vector.x};

        // Initial offset, follow along the edges' normals, inwards.
        auto left_inner_offset = -left_edge_normal * outline_thickness;
        auto right_inner_offset = -right_edge_normal * outline_thickness;

        if (beam_arc < 180.f)
        {
            // The thickness being perpendicular from the edges,
            // the inner lines just crosses path on the height,
            // so just use that point.
            left_inner_offset = middle * outline_thickness / sinf(glm::radians(beam_arc / 2.f));
            right_inner_offset = left_inner_offset;
        }
        else
        {
            // Make it shrink nicely as it grows up to 360 deg.
            // For that, we use the edge's normal against the height which will change from 0 to 90deg.
            // Also flip the direction so our points stay inside the beam.
            auto thickness_scale = -glm::dot(middle, right_edge_normal);
            left_inner_offset *= thickness_scale;
            right_inner_offset *= thickness_scale;
        }

        renderer.drawTexturedQuad(
            "gradient.png",
            arc_center, arc_center + left_inner_offset,
            arc_center + left_edge - left_edge_normal * outline_thickness, arc_center + left_edge,
            {0.0f, 0.5f}, {1.0f, 0.5f}, {1.0f, 0.5f}, {0.0f, 0.5f},
            color
        );

        renderer.drawTexturedQuad(
            "gradient.png",
            arc_center, arc_center + right_inner_offset,
            arc_center + right_edge - right_edge_normal * outline_thickness, arc_center + right_edge,
            {0.0f, 0.5f}, {1.0f, 0.5f}, {1.0f, 0.5f}, {0.0f, 0.5f},
            color
        );
    }
};

void BeamWeaponSystem::renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity entity, glm::vec2 screen_position, float scale, float rotation, BeamWeaponSys& beamsystem)
{
    if (RadarRenderSystem::current_flags & RadarRenderSystem::FlagHideBeamArcs)
        return;

    if (entity != my_spaceship)
    {
        auto scanstate = entity.getComponent<ScanState>();
        if (scanstate && my_spaceship && scanstate->getStateFor(my_spaceship) != ScanState::State::FullScan)
            return;
    }

    auto mounts = entity.getComponent<Mounts>();
    if (!mounts) return;

    // For each beam mount ...
    for (auto& mount : mounts->mounts)
    {
        if (mount.type != MountType::BeamWeapon) continue;

        // Draw beam arcs only if the beam has a range. A beam with range 0
        // effectively doesn't exist; exit if that's the case.
        if (mount.range == 0.0f) continue;

        // If the beam is cooling down, flash and fade the arc color.
        glm::u8vec4 color = Tween<glm::u8vec4>::linear(std::max(0.0f, mount.cooldown), 0, mount.cycle_time, mount.arc_color, mount.arc_color_fire);

        // Initialize variables from the beam's data.
        float beam_direction = mount.direction;
        float beam_arc = mount.arc;
        float beam_range = mount.range;

        // Set the beam's origin on radar to its relative position on the mesh.
        auto beam_offset = rotateVec2(glm::vec2(mount.position.x, mount.position.y) * scale, rotation);
        auto arc_center = beam_offset + screen_position;

        drawArc(renderer, arc_center, rotation + (beam_direction - beam_arc * 0.5f), beam_arc, beam_range * scale, color);

        // If the beam is turreted, draw the turret's arc. Otherwise, exit.
        if (mount.turret_arc == 0.0f) continue;

        // Initialize variables from the turret data.
        float turret_arc = mount.turret_arc;
        float turret_direction = mount.turret_direction;

        // Draw the turret's bounds, at half the transparency of the beam's.
        // TODO: Make this color configurable.
        color.a /= 4;

        drawArc(renderer, arc_center, rotation + (turret_direction - turret_arc * 0.5f), turret_arc, beam_range * scale, color);
    }
}

void BeamWeaponSystem::renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity entity, glm::vec2 screen_position, float scale, float rotation, BeamEffect& beam_effect)
{
    // Initialize beam origin and impact positions.
    glm::vec2 source_position = screen_position;
    glm::vec2 target_position = screen_position;

    // Calculate source position with offset.
    if (beam_effect.source)
    {
        if (auto source_transform = beam_effect.source.getComponent<sp::Transform>())
            source_position = screen_position + (rotateVec2(glm::vec2(beam_effect.source_offset.x, beam_effect.source_offset.y), source_transform->getRotation())) * scale;
    }

    // Calculate target position.
    if (auto entity_transform = entity.getComponent<sp::Transform>())
        target_position = screen_position + rotateVec2(beam_effect.target_location - entity_transform->getPosition(), rotation - entity_transform->getRotation()) * scale;

    // Draw beam ray as a line that fades over lifetime.
    glm::u8vec4 beam_color = beam_effect.beam_color;
    beam_color.a = static_cast<int>(std::min(255.0f, beam_effect.lifetime * beam_color.a));
    renderer.drawLine(source_position, target_position, 2.0f, beam_color);

    // Draw impact circle at target location.
    float impact_radius = 15.0f * scale;
    renderer.fillCircle(target_position, impact_radius, beam_color);
}
