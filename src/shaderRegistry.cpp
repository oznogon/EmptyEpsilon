#include "shaderRegistry.h"

#include <glm/glm.hpp>

namespace ShaderRegistry
{
    namespace
    {
        glm::mat4 projection;
        glm::mat4 view;
        glm::vec3 camera; // World space camera position.
        glm::vec3 fog_color{0.0f};
        float fog_distance = 0.0f;
        float fog_strength = 1.0f;
    }

    glm::mat4 toClipSpaceProjection(glm::mat4 projection)
    {
        // GLM builds GL-style projections with clip-space Z in [-1, 1],
        // while SDL GPU clip space uses [0, 1] on every backend. Remap
        // z so the near plane is 0 and the far plane is 1.
        projection[2][2] = 0.5f * (projection[2][2] + projection[2][3]);
        projection[3][2] = 0.5f * (projection[3][2] + projection[3][3]);
#ifdef SP_WITH_WEBGPU
        // WebGPU's clip-space Y runs opposite to SDL's native GPU backends.
        // Flip the 3D projection once here so scenes match native instead
        // of appearing upside down.
        projection[1][1] *= -1.0f;
#endif
        return projection;
    }

    void updateProjectionView(std::optional<std::reference_wrapper<const glm::mat4>> projection_in, std::optional<std::reference_wrapper<const glm::mat4>> view_in, float time)
    {
        (void)time;
        if (projection_in.has_value()) projection = projection_in.value();
        if (view_in.has_value())
        {
            view = view_in.value();
            camera = glm::inverse(view)[3];
        }
        // GPU backend pushes blocks per draw (Gpu3D); no uniform locations.
    }

    glm::mat4 getActiveView()
    {
        return view;
    }

    glm::mat4 getActiveProjection()
    {
        return projection;
    }

    glm::vec3 getActiveCamera()
    {
        return camera;
    }

    void setFog(glm::vec3 color, float distance, float strength)
    {
        fog_color = color;
        fog_distance = distance;
        fog_strength = strength;
    }

    glm::vec3 getFogColor()
    {
        return fog_color;
    }

    float getFogDistance()
    {
        return fog_distance;
    }

    float getFogStrength()
    {
        return fog_strength;
    }
}
