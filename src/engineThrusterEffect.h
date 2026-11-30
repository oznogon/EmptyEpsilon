#pragma once

#include <memory>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace sp
{
    class BasicTexture;
}
class Mesh;

// Shader-driven engine thruster effect that renders a noise texture across a
// cone, scaled to impulse engine parameters.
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
    void renderInternal(const glm::mat4& model_matrix, const glm::vec3& color, float power, float time, float opacity);

    bool enabled = true;
    bool load_attempted = false;
    bool available = false;

    Mesh* mesh = nullptr;
    std::unique_ptr<sp::BasicTexture> noise_texture;
};
