#pragma once

#include "ecs/entity.h"

class MissileWeaponTarget
{
public:
    sp::ecs::Entity entity;
    uint32_t revision = 0;

    sp::ecs::Entity getEntity() const { return entity; }
    void setEntity(sp::ecs::Entity new_entity)
    {
        if (entity == new_entity) return;
        entity = new_entity;
        revision++;
    }
};
