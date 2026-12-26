#pragma once

#include "systems/rendering.h"

class EngineThrusterRenderSystem : public sp::ecs::System, public Render3DInterface<EngineEmitter, true>
{
public:
    void update(float delta) override;
    void render3D(sp::ecs::Entity e, sp::Transform& transform, EngineEmitter& ee) override;
};

// Render shader-based thrusters during the singularity pass's transparent
// overlay pass.
void renderEngineThrusterOverlay();
