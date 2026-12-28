#pragma once

#include <algorithm>
#include <cstddef>

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>

namespace SceneProjection
{
    inline float effectiveFarPlane(float far_plane, size_t render_list_count)
    {
        return far_plane * static_cast<float>(std::max<size_t>(render_list_count, 1));
    }

    inline glm::mat4 applyObliqueClipPlane(glm::mat4 projection,
        const glm::vec4& view_space_clip_plane, float far_plane, bool* applied = nullptr)
    {
        if (applied) *applied = false;
        // Keep the side where dot(normal, view_pos) + w >= 0. The camera is at
        // the view-space origin, so w < 0 means the camera is on the near side.
        const glm::vec4 far_center(0.0f, 0.0f, -far_plane, 1.0f);
        const float far_denom = glm::dot(view_space_clip_plane, far_center);
        if (view_space_clip_plane.w >= -1e-4f || far_denom <= 1e-3f)
            return projection;

        const float scale = far_plane / far_denom;
        // Replace the clip-space z row so the oblique plane maps to the near plane.
        projection[0][2] = scale * view_space_clip_plane.x;
        projection[1][2] = scale * view_space_clip_plane.y;
        projection[2][2] = scale * view_space_clip_plane.z;
        projection[3][2] = scale * view_space_clip_plane.w;
        if (applied) *applied = true;
        return projection;
    }
}
