#pragma once

#include <vector>

#include <glm/mat4x4.hpp>

#include "components/decals.h"

class Mesh;

namespace DecalRenderer
{
    void renderMeshDecals(const glm::mat4& model_matrix, Mesh* mesh, const std::vector<Decal>& decals);
    void renderBackgroundSkyboxLayers(
        const glm::mat4& projection,
        const glm::mat4& view,
        float scale,
        const std::vector<BackgroundSkyboxLayer>& layers);
}
