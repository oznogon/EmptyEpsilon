#pragma once

#include <memory>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace sp
{
    class BasicTexture;
}
struct SDL_GPUBuffer;
struct SDL_GPUDevice;

// Shader-driven engine thruster effect (Pioneer-style): four intersecting
// flame planes around the exhaust axis plus an axial glow stack, scaled to
// impulse engine parameters by the caller's model matrix (local +X toward
// the nozzle, flame extends to x=-1).
class EngineThrusterEffect
{
public:
    static void setEnabled(bool enabled);
    static bool isEnabled();
    static bool isActive();
    static void render(const glm::mat4& model_matrix, const glm::vec3& color, float power, float time, float opacity);
    static void cleanup();

private:
    EngineThrusterEffect();
    ~EngineThrusterEffect();

    static EngineThrusterEffect& get();

    bool ensureLoaded();
    void releaseBuffers(SDL_GPUDevice* device);
    void renderInternal(const glm::mat4& model_matrix, const glm::vec3& color, float power, float time, float opacity);

    bool enabled = true;
    bool load_attempted = false;
    bool available = false;

    SDL_GPUBuffer* flame_buffer = nullptr;
    unsigned int flame_vertex_count = 0;
    SDL_GPUBuffer* glow_buffer = nullptr;
    unsigned int glow_vertex_count = 0;
    std::unique_ptr<sp::BasicTexture> noise_texture;
};
