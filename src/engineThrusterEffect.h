#pragma once

#include <memory>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace sp
{
    class BasicTexture;
    class Shader;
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
    sp::Shader* shader = nullptr;
    std::unique_ptr<sp::BasicTexture> noise_texture;

    int projection_uniform = -1;
    int view_uniform = -1;
    int model_uniform = -1;
    int normal_matrix_uniform = -1;
    int time_uniform = -1;
    int power_uniform = -1;
    int color_uniform = -1;
    int noise_uniform = -1;
    int opacity_uniform = -1;

    int position_attribute = -1;
    int texcoords_attribute = -1;
    int normal_attribute = -1;
};
