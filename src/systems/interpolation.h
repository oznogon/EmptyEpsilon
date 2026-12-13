#pragma once

#include "ecs/system.h"

// Interpolate the Transforms of moving entities between replicated updates on
// clients, instead of snapping to each update as it arrives.
// TransformReplication records a snapshot on each update, so sample recent
// updates and write the result each frame. Must run after BasicMovementSystem!
class InterpolationSystem : public sp::ecs::System
{
public:
    void update(float delta) override;

private:
    // Sample this far behind the newest replicated update. For example, if the
    // network rate is 20 Hz (0.05), sample two intervals back (0.1).
    static constexpr float interpolation_delay = 0.1f;
};
