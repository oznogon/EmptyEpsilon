#include "systems/engineThruster.h"
#include "engineThrusterEffect.h"
#include "engine.h"
#include "gpuRender3D.h"
#include "singularityRenderer.h"

#include "components/impulse.h"
#include "ecs/query.h"

#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

// Null update to silence compiler.
void EngineThrusterRenderSystem::update(float delta)
{
    (void)delta;
}

static void renderEngineThruster(sp::ecs::Entity e, sp::Transform& transform, EngineEmitter& ee,
    ImpulseEngine* impulse_override = nullptr,
    MeshRenderComponent* mrc_override = nullptr)
{
    // Don't bother if the engine effect isn't enabled.
    if (!EngineThrusterEffect::isActive()) return;

    // Don't bother if the impuluse engine doesn't exist or mesh rendering isn't
    // occuring.
    const auto impulse = impulse_override ? impulse_override : e.getComponent<ImpulseEngine>();
    const auto mrc = mrc_override ? mrc_override : e.getComponent<MeshRenderComponent>();
    if (!impulse || !mrc || ee.emitters.empty()) return;

    // Don't bother if the impulse engine isn't engaged.
    const float power = std::abs(impulse->actual);
    if (power <= 0.001f) return;

    // Render each emitter and pass impulse engine properties to the shader.
    for (size_t i = 0; i < ee.emitters.size(); i++)
    {
        // Don't bother if the emitter scale is near-zero.
        const auto& emitter = ee.emitters[i];
        if (std::abs(emitter.scale) <= 0.001f) continue;

        const float time = engine->getElapsedTime();
        const float phase_offset = static_cast<float>(e.getIndex()) * 1.771f + static_cast<float>(i) * 0.371f;
        const float phase = time + phase_offset;
        const EngineThrusterScale thruster_scale = calculateEngineThrusterScale(*impulse, emitter.scale, time, phase_offset);
        const float radius = thruster_scale.radius;

        if (radius <= 0.001f) continue;

        float bank_angle = 0.0f;
        if (auto* animation = e.getComponent<MeshRenderAnimation>())
            bank_angle = animation->bank_angle;
        glm::mat4 model_matrix = glm::translate(glm::mat4(1.0f), calculateEngineEmitterPosition(transform, bank_angle, emitter));
        model_matrix = glm::rotate(model_matrix, glm::radians(transform.getRotation()), glm::vec3(0.0f, 0.0f, 1.0f));
        model_matrix = glm::scale(model_matrix, glm::vec3(thruster_scale.length, radius, radius));

        EngineThrusterEffect::render(
            model_matrix,
            emitter.color * thruster_scale.color_intensity,
            power,
            phase,
            thruster_scale.opacity
        );
    }
}

void EngineThrusterRenderSystem::render3D(sp::ecs::Entity e, sp::Transform& transform, EngineEmitter& ee)
{
    // Deferred to the singularity overlay pass when rendering a lensed view.
    if (SingularityRenderPass::isPassActive()) return;
    renderEngineThruster(e, transform, ee);
}

void renderEngineThrusterOverlay()
{
    if (!EngineThrusterEffect::isActive()) return;

    for (auto [entity, ee, transform, impulse, mrc] :
        sp::ecs::Query<EngineEmitter, sp::Transform, ImpulseEngine, MeshRenderComponent>())
    {
        if (!RenderSystem::current_ignore_nebula_occlusion
            && !entity.hasComponent<NeverRadarBlocked>()
            && !entity.hasComponent<RadarBlock>()
            && RenderSystem::isOccludedByNebula(
                glm::vec2(camera_position.x, camera_position.y), transform.getPosition()))
            continue;
        renderEngineThruster(entity, transform, ee, &impulse, &mrc);
    }
}
