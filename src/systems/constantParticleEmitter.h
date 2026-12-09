#pragma once

#include "ecs/system.h"

class ConstantParticleEmitterSystem : public sp::ecs::System
{
public:
    void update(float delta) override;
};
