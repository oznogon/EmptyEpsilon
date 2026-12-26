#include "shaderRegistry.h"

#include "graphics/gpuContext.h"
#include "graphics/renderTarget.h"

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
        // GLM_FORCE_DEPTH_ZERO_TO_ONE produces SDL GPU's native [0, 1] depth
        // range. On 32-bit float depth targets, reverse it and map near to 1
        // and far to 0.
        if (sp::gpu::isReversedDepthFormat(sp::RenderTarget::getGpuDepthFormat()))
        {
            for (int col = 0; col < 4; ++col)
                projection[col][2] = projection[col][3] - projection[col][2];
        }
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
        if (projection_in.has_value())
            projection = toClipSpaceProjection(projection_in.value());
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

    glm::vec3 getActiveCameraForward()
    {
        return glm::normalize(glm::vec3(glm::inverse(view) * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f)));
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
