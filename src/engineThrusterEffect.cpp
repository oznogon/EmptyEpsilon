#include "engineThrusterEffect.h"

#include "glObjects.h"
#include "logging.h"
#include "mesh.h"
#include "preferenceManager.h"
#include "resources.h"
#include "shaderManager.h"
#include "shaderRegistry.h"

#include <graphics/image.h>
#include <graphics/opengl.h>
#include <graphics/texture.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

EngineThrusterEffect::EngineThrusterEffect()
{
}

EngineThrusterEffect::~EngineThrusterEffect()
{
}

void EngineThrusterEffect::setEnabled(bool enabled)
{
    get().enabled = enabled;
}

bool EngineThrusterEffect::isEnabled()
{
    return get().enabled;
}

bool EngineThrusterEffect::isActive()
{
    auto& effect = get();
    return effect.enabled && effect.ensureLoaded();
}

void EngineThrusterEffect::render(const glm::mat4& model_matrix, const glm::vec3& color, float power, float time, float opacity)
{
    get().renderInternal(model_matrix, color, power, time, opacity);
}

void EngineThrusterEffect::cleanup()
{
    auto& effect = get();
    effect.available = false;
    effect.load_attempted = false;
    effect.noise_texture.reset();
    effect.mesh = nullptr;
    effect.shader = nullptr;
}

EngineThrusterEffect& EngineThrusterEffect::get()
{
    static EngineThrusterEffect effect;
    return effect;
}

bool EngineThrusterEffect::ensureLoaded()
{
    if (load_attempted) return available;

    load_attempted = true;

    // Don't bother rendering when running headless.
    if (PreferencesManager::get("headless") != "" || !gl::isAvailable())
        return false;

    // Don't bother rendering if the engineThruster shader or thruster_cone mesh
    // are missing.
    shader = ShaderManager::getShader("shaders/engineThruster");
    mesh = Mesh::getMesh("mesh/thruster_cone.obj");
    if (!shader || !mesh)
    {
        LOG(Warning, "[engineThruster] Failed to load the thruster shader or cone mesh.");
        return false;
    }

    // Don't bother rendering if the perlin noise texture is missing.
    P<ResourceStream> noise_stream = getResourceStream("perlin_noise.png");
    sp::Image noise_image;
    if (!noise_stream || !noise_image.loadFromStream(noise_stream))
    {
        LOG(Warning, "[engineThruster] Failed to load perlin_noise.png.");
        return false;
    }

    // Tile the perlin noise.
    noise_texture = std::make_unique<sp::BasicTexture>(noise_image);
    noise_texture->setRepeated(true);
    noise_texture->setSmooth(true);

    // Set up the shader parameters.
    shader->bind();

    projection_uniform = shader->getUniformLocation("u_projection");
    view_uniform = shader->getUniformLocation("u_view");
    model_uniform = shader->getUniformLocation("u_model");
    normal_matrix_uniform = shader->getUniformLocation("u_normal_matrix");
    time_uniform = shader->getUniformLocation("u_time");
    power_uniform = shader->getUniformLocation("u_power");
    color_uniform = shader->getUniformLocation("u_color");
    noise_uniform = shader->getUniformLocation("u_noise");
    opacity_uniform = shader->getUniformLocation("u_opacity");

    position_attribute = shader->getAttributeLocation("a_position");
    texcoords_attribute = shader->getAttributeLocation("a_texcoords");
    normal_attribute = shader->getAttributeLocation("a_normal");

    glUseProgram(GL_NONE);

    if (projection_uniform < 0 || view_uniform < 0 || model_uniform < 0
        || normal_matrix_uniform < 0 || time_uniform < 0 || power_uniform < 0
        || color_uniform < 0 || noise_uniform < 0 || opacity_uniform < 0
        || position_attribute < 0 || texcoords_attribute < 0 || normal_attribute < 0)
    {
        LOG(Warning, "[engineThruster] The thruster shader is missing required uniforms or attributes.");
        noise_texture.reset();
        return false;
    }

    available = true;
    LOG(Info, "[engineThruster] Loaded shader-based engine exhaust.");
    return true;
}

void EngineThrusterEffect::renderInternal(const glm::mat4& model_matrix, const glm::vec3& color, float power, float time, float opacity)
{
    if (!available) return;

    const glm::mat4 projection = ShaderRegistry::getActiveProjection();
    const glm::mat4 view = ShaderRegistry::getActiveView();
    const glm::mat3 normal_matrix = glm::transpose(glm::inverse(glm::mat3(view * model_matrix)));

    // Render the mesh with the engineThruster shader.
    shader->bind();

    glUniformMatrix4fv(projection_uniform, 1, GL_FALSE, glm::value_ptr(projection));
    glUniformMatrix4fv(view_uniform, 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(model_uniform, 1, GL_FALSE, glm::value_ptr(model_matrix));
    glUniformMatrix3fv(normal_matrix_uniform, 1, GL_FALSE, glm::value_ptr(normal_matrix));
    glUniform1f(time_uniform, time);
    glUniform1f(power_uniform, power);
    glUniform1f(opacity_uniform, opacity);
    glUniform3fv(color_uniform, 1, glm::value_ptr(color));

    glActiveTexture(GL_TEXTURE0);
    noise_texture->bind();
    glUniform1i(noise_uniform, 0);

    {
        gl::ScopedVertexAttribArray positions(position_attribute);
        gl::ScopedVertexAttribArray texcoords(texcoords_attribute);
        gl::ScopedVertexAttribArray normals(normal_attribute);

        mesh->render(positions.get(), texcoords.get(), normals.get(), -1);
    }

    glUseProgram(GL_NONE);
}
