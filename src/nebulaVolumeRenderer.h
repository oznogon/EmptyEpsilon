#pragma once

#include <glm/vec3.hpp>
#include <cstdint>

// Deterministic CPU-side placement for 3D cloud billboards.
namespace NebulaVolumeRenderer
{
    // Sample a deterministic cloud centre in local nebula coordinates.
    // xy are scaled by radius and z by height.
    bool sampleCloudPosition(uint32_t seed, int index, float radius, float height, glm::vec3& out);
}
