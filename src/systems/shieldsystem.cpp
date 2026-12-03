#include "systems/shieldsystem.h"

#include "components/shields.h"
#include "components/docking.h"
#include "components/reactor.h"
#include "components/scanning.h"
#include "components/rendering.h"
#include "ecs/query.h"
#include "playerInfo.h"
#include "tween.h"

#include "engine.h"
#include "mesh.h"
#include "shaderRegistry.h"
#include "textureManager.h"
#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/renderTarget.h>
#include <SDL3/SDL_gpu.h>


void ShieldSystem::update(float delta)
{
    for(auto [entity, shields, reactor] : sp::ecs::Query<Shields, sp::ecs::optional<Reactor>>())
    {
        // If shields are calibrating, tick the calibration delay. Factor shield
        // subsystem effectiveness when determining the tick rate.
        if (shields.calibration_delay > 0.0f) {
            shields.calibration_delay -= delta * (shields.front_system.getSystemEffectiveness() + shields.rear_system.getSystemEffectiveness()) * 0.5f;
            shields.active = false;
        }
        if (shields.active && reactor) {
            // Consume power if shields are enabled.
            if (!reactor->useEnergy(delta * shields.energy_use_per_second))
                shields.active = false;
        }
        int n = 0;
        for(auto& shield : shields.entries)
        {
            if (shield.level < shield.max)
            {
                float rate = 0.3f;
                rate *= shields.getSystemForIndex(n).getSystemEffectiveness();

                auto port = entity.getComponent<DockingPort>();
                if (port && port->state == DockingPort::State::Docked && port->target)
                {
                    auto bay = port->target.getComponent<DockingBay>();
                    if (bay && (bay->flags & DockingBay::ChargeShield))
                        rate *= 4.0f;
                }

                shield.level = std::min(shield.max, shield.level + delta * rate);
            } else {
                shield.level = shield.max;
            }

            if (shield.hit_effect > 0.0f)
                shield.hit_effect = std::max(0.0f, shield.hit_effect * expf(-4.0f * delta));
            else
                shield.hit_effect = 0.0f;
            n++;
        }

    }
}

void ShieldSystem::render3D(sp::ecs::Entity e, sp::Transform& transform, Shields& shields)
{
    if (shields.entries.empty()) return;
    auto physics = e.getComponent<sp::Physics>();
    if (!physics) return;
    auto radius = physics->getSize().x;

    auto position = transform.getPosition();
    auto rotation = transform.getRotation();
    auto model_matrix = glm::translate(glm::identity<glm::mat4>(), glm::vec3{ position.x, position.y, 0.f });
    model_matrix = glm::rotate(model_matrix, glm::radians(rotation), glm::vec3{ 0.f, 0.f, 1.f });

    // Try to get the ship's mesh for shield rendering
    Mesh* ship_mesh = nullptr;
    float ship_scale = 1.0f;
    glm::vec3 ship_offset{};
    auto mrc = e.getComponent<MeshRenderComponent>();
    if (mrc) {
        ship_mesh = mrc->getMesh();
        ship_scale = mrc->scale;
        ship_offset = mrc->mesh_offset;
    }
#ifdef __EMSCRIPTEN__
    // The WebGPU shell pipeline currently trips a wasm bounds fault on the
    // ship-mesh path. Use the generic sphere fallback until that pipeline is
    // fixed.
    ship_mesh = nullptr;
#endif

    float angle = 0.0f;
    float arc = 360.0f / shields.entries.size();
    for(auto& shield : shields.entries)
    {
        if (shield.hit_effect > 0.0f)
        {
            auto alpha = (shield.level / shield.max) * shield.hit_effect;

            // Use ship geometry with shader-based shell rendering if available
            if (ship_mesh) {
                // Build transformation matrix for ship mesh
                // Add 180-degree rotation to match ship mesh coordinate system
                auto shield_matrix = glm::rotate(model_matrix, glm::radians(180.0f), glm::vec3(0.f, 0.f, 1.f));
                shield_matrix = glm::translate(shield_matrix, ship_offset);
                shield_matrix = glm::scale(shield_matrix, glm::vec3(ship_scale));

                SDL_GPUDevice* device = sp::gpu::getDevice();
                SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
                SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
                const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("shield");
                SDL_GPUGraphicsPipeline* pipeline = (device && pass && stages) ? Gpu3D::getPipeline(device,
                    stages, &Gpu3D::meshLayout(), Gpu3D::currentBlend(), Gpu3D::currentDepthWrite(),
                    Gpu3D::DepthTest::On, Gpu3D::Cull::None, Gpu3D::Topology::Triangles,
                    -1.0f) : nullptr;
                SDL_GPUTexture* gpu_texture = nullptr;
                SDL_GPUSampler* sampler = nullptr;
                if (pipeline && Gpu3D::resolveTexture(device,
                        textureManager.getTexture("texture/shield_hit_effect.png"), gpu_texture, sampler))
                {
                    // Polygon offset (-1,-1) becomes depth bias; cull off for shell.
                    SDL_BindGPUGraphicsPipeline(pass, pipeline);
                    Gpu3D::pushShield(commands, glm::vec4(0.5f, 0.7f, 1.0f, alpha),
                        ShaderRegistry::getActiveCamera(), radius * 0.02f / ship_scale, shield_matrix);
                    Gpu3D::bindOneSampler(pass, gpu_texture, sampler);
                    ship_mesh->renderGpu(pass);
                }
            } else {
                // Fallback to sphere rendering with basic shader
                auto shield_matrix = glm::rotate(model_matrix, glm::radians(angle), glm::vec3(0.f, 0.f, 1.f));
                shield_matrix = glm::scale(shield_matrix, 1.2f * glm::vec3(radius));
                auto mesh = shields.entries.size() > 1 ? Mesh::getMesh("mesh/half_sphere.obj") : Mesh::getMesh("mesh/sphere.obj");

                SDL_GPUDevice* device = sp::gpu::getDevice();
                SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
                SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
                const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("basic");
                SDL_GPUGraphicsPipeline* pipeline = (device && pass && stages) ? Gpu3D::getPipeline(device,
                    stages, &Gpu3D::meshLayout(), Gpu3D::currentBlend(), Gpu3D::currentDepthWrite(),
                    Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles) : nullptr;
                SDL_GPUTexture* gpu_texture = nullptr;
                SDL_GPUSampler* sampler = nullptr;
                if (pipeline && mesh && Gpu3D::resolveTexture(device,
                        textureManager.getTexture("texture/shield_hit_effect.png"), gpu_texture, sampler))
                {
                    SDL_BindGPUGraphicsPipeline(pass, pipeline);
                    Gpu3D::pushVertexModel(commands, shield_matrix);
                    Gpu3D::pushBasic(commands, glm::vec4(alpha, alpha, alpha, 1.0f));
                    Gpu3D::bindOneSampler(pass, gpu_texture, sampler);
                    mesh->renderGpu(pass);
                }
            }
        }
        angle += arc;
    }
}

void ShieldSystem::renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity e, glm::vec2 screen_position, float scale, float rotation, Shields& shields)
{
    if (RadarRenderSystem::current_flags & RadarRenderSystem::FlagHideShields)
        return;
    if (!shields.active)
        return;
    auto scanstate = e.getComponent<ScanState>();
    bool show_levels = (!my_spaceship || my_spaceship == e || !scanstate || scanstate->getStateFor(my_spaceship) == ScanState::State::FullScan);
    float sprite_scale = scale * 300.0f;
    if (auto trace = e.getComponent<RadarTrace>()) {
        auto size = trace->radius * scale * 2.0f;
        size = std::clamp(size, trace->min_size, trace->max_size);
        sprite_scale = size;
    }
    else if (auto physics = e.getComponent<sp::Physics>()) {
        sprite_scale = scale * physics->getSize().x * 2.0f;
    }

    if (shields.entries.size() == 1)
    {
        glm::u8vec4 color = glm::u8vec4(255, 255, 255, 64);
        if (show_levels)
        {
            float level = shields.entries[0].level / shields.entries[0].max;
            color = Tween<glm::u8vec4>::linear(level, 1.0f, 0.0f, glm::u8vec4(128, 128, 255, 128), glm::u8vec4(255, 0, 0, 64));
        }
        if (shields.entries[0].hit_effect > 0.0f)
        {
            color = Tween<glm::u8vec4>::linear(shields.entries[0].hit_effect, 0.0f, 1.0f, color, glm::u8vec4(255, 0, 0, 128));
        }
        renderer.drawSprite("shield_circle.png", screen_position, sprite_scale * 1.15f * 2.0f, color);
    }else if (shields.entries.size() > 1) {
        float direction = rotation;
        float arc = 360.0f / float(shields.entries.size());

        for(auto& shield : shields.entries)
        {
            glm::u8vec4 color = glm::u8vec4(255, 255, 255, 64);
            if (show_levels)
            {
                float level = shield.level / shield.max;
                color = Tween<glm::u8vec4>::linear(level, 1.0f, 0.0f, glm::u8vec4(128, 128, 255, 128), glm::u8vec4(255, 0, 0, 64));
            }
            if (shield.hit_effect > 0.0f)
            {
                color = Tween<glm::u8vec4>::linear(shield.hit_effect, 0.0f, 1.0f, color, glm::u8vec4(255, 0, 0, 128));
            }

            glm::vec2 delta_a = vec2FromAngle(direction - arc / 2.0f);
            glm::vec2 delta_b = vec2FromAngle(direction);
            glm::vec2 delta_c = vec2FromAngle(direction + arc / 2.0f);

            auto p0 = screen_position + delta_b * sprite_scale * 0.05f;
            renderer.drawTexturedQuad("shield_circle.png",
                p0,
                p0 + delta_a * sprite_scale * 1.15f,
                p0 + delta_b * sprite_scale * 1.15f,
                p0 + delta_c * sprite_scale * 1.15f,
                glm::vec2(0.5, 0.5),
                glm::vec2(0.5, 0.5) + delta_a * 0.5f,
                glm::vec2(0.5, 0.5) + delta_b * 0.5f,
                glm::vec2(0.5, 0.5) + delta_c * 0.5f,
                color);
            direction += arc;
        }
    }
}
