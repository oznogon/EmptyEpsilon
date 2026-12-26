#pragma once

#include <glm/vec3.hpp>

class ConstantParticleEmitter
{
public:
    float interval = 0.1f;
    float delay = 0.0f;

    float travel_random_range = 0.0f;
    glm::vec3 start_color = glm::vec3(1, 0.8, 0.8);
    glm::vec3 end_color = glm::vec3(0, 0, 0);
    float start_size = 5.0f;
    float end_size = 20.0f;
    float life_time = 5.0f;
    // Face the camera position when true, or align with the camera forward vector when false.
    bool face_camera = true;
};
