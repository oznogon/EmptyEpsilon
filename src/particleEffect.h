#pragma once

#include "Updatable.h"

#include <glm/vec3.hpp>
#include <glm/mat4x4.hpp>

struct SDL_GPUBuffer;

struct ParticleData
{
    glm::vec3 position{};
    glm::vec3 color{};
    float size{};
};
class Particle
{
public:
    // World positions stay double until render time, where they are made
    // camera-relative and uploaded as float.
    glm::dvec3 start_position{};
    glm::dvec3 end_position{};
    ParticleData start;
    ParticleData end;
    float life_time;
    float max_life_time;
};

class ParticleEngine : public Updatable
{
    static ParticleEngine* particleEngine;

    static constexpr size_t vertices_per_instance = 4; // a quad...
    static constexpr size_t elements_per_instance = 6; // ... made of two triangles (ES2 has no support for GL_QUADS)
    static constexpr size_t instances_per_draw = (std::numeric_limits<uint16_t>::max() + 1) / vertices_per_instance; // Number of particles that a single draw can handle.
    static constexpr size_t max_vertex_count = instances_per_draw * vertices_per_instance; // Maximum number of vertices per draw call.

public:
    static void render(const glm::mat4& projection, const glm::mat4& view);
    virtual void update(float delta) override;

    static void spawn(glm::dvec3 position, glm::dvec3 end_position, glm::vec3 color, glm::vec3 end_color, float size, float end_size, float life_time);
    static void spawn(glm::vec3 position, glm::vec3 end_position, glm::vec3 color, glm::vec3 end_color, float size, float end_size, float life_time) { spawn(glm::dvec3(position), glm::dvec3(end_position), color, end_color, size, end_size, life_time); }
    static void cleanup();

private:
    ParticleEngine();
    void doRender(const glm::mat4& projection, const glm::mat4& view);
    void doSpawn(glm::dvec3 position, glm::dvec3 end_position, glm::vec3 color, glm::vec3 end_color, float size, float end_size, float life_time);

    // GPU mirrors: interleaved ParticleData block + uv block + indices.
    SDL_GPUBuffer* gpu_vertex_buffer = nullptr;
    SDL_GPUBuffer* gpu_uv_buffer = nullptr;
    SDL_GPUBuffer* gpu_index_buffer = nullptr;

    std::vector<Particle> particles;
    std::vector<Particle>::iterator first_expired;

    std::vector<ParticleData> particles_renderdata;
};
