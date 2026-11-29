#include "decalRenderer.h"
#include "mesh.h"
#include "graphics/image.h"
#include "graphics/opengl.h"
#include "graphics/texture.h"
#include "glObjects.h"
#include "preferenceManager.h"
#include "shaderManager.h"
#include "shaderRegistry.h"
#include "textureManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include <glm/geometric.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace
{
// GLES2 guarantees 16 fragment uniform vectors. Each decal uses one mat4
// (four vectors), so two decals per pass leaves room for lighting and fog.
constexpr int MAX_MESH_DECALS_PER_PASS = 2;
constexpr float AUTO_DECAL_SIZE_FRACTION = 0.1f;

bool isHeadless()
{
    return PreferencesManager::get("headless") != "";
}

sp::Texture* getFallbackTexture()
{
    // Intentionally leaked: the texture must not be destroyed after the OpenGL
    // context is shut down.
    static sp::Texture* fallback = nullptr;
    if (!fallback)
    {
        sp::Image image({1, 1}, glm::u8vec4{0, 0, 0, 0});
        fallback = new sp::BasicTexture(image);
    }
    return fallback;
}

glm::vec3 skyboxFaceUVToPosition(int face, glm::vec2 uv)
{
    const float s = uv.x * 2.0f - 1.0f;
    const float t = uv.y * 2.0f - 1.0f;

    glm::vec3 direction{0.0f};
    switch (face)
    {
    case 0: direction = glm::vec3{-s, -t, -1.0f}; break; // back
    case 1: direction = glm::vec3{-1.0f, -t, s}; break;  // left
    case 2: direction = glm::vec3{s, -t, 1.0f}; break;   // front
    case 3: direction = glm::vec3{1.0f, -t, -s}; break;  // right
    case 4: direction = glm::vec3{s, 1.0f, t}; break;    // top
    case 5: direction = glm::vec3{s, -1.0f, -t}; break;  // bottom
    default: return glm::vec3{0.0f};
    }

    // The starbox vertex shader samples with (x, z, -y), so undo that here.
    return glm::vec3{direction.x, -direction.z, direction.y};
}

struct MeshDecalDraw
{
    glm::mat4 transform;
    sp::Texture* texture = nullptr;
};

glm::mat4 buildDecalTransform(const glm::mat4& model_matrix, const MeshSurfacePoint& surface, const Decal& decal, float auto_size)
{
    const glm::mat3 model_rotation = glm::mat3(model_matrix);
    const glm::mat3 normal_matrix = glm::transpose(glm::inverse(model_rotation));

    const glm::vec3 anchor = glm::vec3(model_matrix * glm::vec4(surface.position, 1.0f));
    const glm::vec3 normal = glm::normalize(normal_matrix * surface.normal);
    const glm::vec3 tangent = glm::normalize(model_rotation * surface.tangent);
    const glm::vec3 bitangent = glm::normalize(model_rotation * surface.bitangent);

    float half_u = decal.half_size.x;
    float half_v = decal.half_size.y;
    if (half_u <= 0.0f)
        half_u = std::max(auto_size, 0.001f);
    if (half_v <= 0.0f)
        half_v = half_u;

    const float angle = glm::radians(-decal.rotation);
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    const glm::vec3 decal_tangent = tangent * c - bitangent * s;
    const glm::vec3 decal_bitangent = tangent * s + bitangent * c;

    const float thickness = std::max(1.0f, std::max(half_u, half_v) * 0.5f);
    const float inv_2hu = 1.0f / (2.0f * half_u);
    const float inv_2hv = 1.0f / (2.0f * half_v);
    const float inv_thickness = 1.0f / thickness;

    const glm::vec4 row0{
        decal_tangent * inv_2hu,
        0.5f - glm::dot(anchor, decal_tangent) * inv_2hu
    };
    const glm::vec4 row1{
        decal_bitangent * inv_2hv,
        0.5f - glm::dot(anchor, decal_bitangent) * inv_2hv
    };
    const glm::vec4 row2{
        normal * inv_thickness,
        -glm::dot(anchor, normal) * inv_thickness
    };
    const glm::vec4 row3{
        0.0f, 0.0f, 0.0f, std::clamp(decal.alpha, 0.0f, 1.0f)
    };

    glm::mat4 transform{1.0f};
    transform[0][0] = row0.x;
    transform[1][0] = row0.y;
    transform[2][0] = row0.z;
    transform[3][0] = row0.w;

    transform[0][1] = row1.x;
    transform[1][1] = row1.y;
    transform[2][1] = row1.z;
    transform[3][1] = row1.w;

    transform[0][2] = row2.x;
    transform[1][2] = row2.y;
    transform[2][2] = row2.z;
    transform[3][2] = row2.w;

    transform[0][3] = row3.x;
    transform[1][3] = row3.y;
    transform[2][3] = row3.z;
    transform[3][3] = row3.w;

    return transform;
}

void restoreMeshDecalState()
{
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
}
}

namespace DecalRenderer
{
void renderMeshDecals(const glm::mat4& model_matrix, Mesh* mesh, const std::vector<Decal>& decals)
{
    if (isHeadless() || !mesh || decals.empty())
        return;

    std::vector<MeshDecalDraw> draws;
    draws.reserve(decals.size());

    const float model_scale = std::max(glm::length(glm::vec3(model_matrix[0])), 0.001f);
    const float auto_size = mesh->greatest_distance_from_center * AUTO_DECAL_SIZE_FRACTION * model_scale;

    for (const auto& decal : decals)
    {
        if (!decal.enabled || decal.texture.empty())
            continue;

        const MeshSurfacePoint surface = mesh->getSurfacePointAtUV(decal.center);
        if (!surface.valid)
            continue;

        sp::Texture* texture = textureManager.getTexture(decal.texture);
        if (!texture)
            continue;

        draws.push_back({buildDecalTransform(model_matrix, surface, decal, auto_size), texture});
    }

    if (draws.empty())
        return;

    ShaderRegistry::ScopedShader shader(ShaderRegistry::Shaders::Decal);
    glUniformMatrix4fv(
        shader.get().uniform(ShaderRegistry::Uniforms::Model),
        1,
        GL_FALSE,
        glm::value_ptr(model_matrix)
    );
    ShaderRegistry::setupLights(shader.get(), model_matrix);

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -1.0f);

    for (size_t offset = 0; offset < draws.size(); offset += MAX_MESH_DECALS_PER_PASS)
    {
        const int count = static_cast<int>(
            std::min<size_t>(MAX_MESH_DECALS_PER_PASS, draws.size() - offset)
        );

        std::array<glm::mat4, MAX_MESH_DECALS_PER_PASS> transforms{};
        for (int i = 0; i < count; i++)
            transforms[i] = draws[offset + i].transform;

        glUniform1i(
            shader.get().uniform(ShaderRegistry::Uniforms::DecalCount),
            count
        );
        glUniformMatrix4fv(
            shader.get().uniform(ShaderRegistry::Uniforms::DecalTransform),
            count,
            GL_FALSE,
            glm::value_ptr(transforms[0])
        );

        for (int i = 0; i < MAX_MESH_DECALS_PER_PASS; i++)
        {
            glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
            sp::Texture* texture = i < count
                ? draws[offset + i].texture
                : getFallbackTexture();
            texture->bind();
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        glActiveTexture(GL_TEXTURE0);

        {
            gl::ScopedVertexAttribArray positions(
                shader.get().attribute(ShaderRegistry::Attributes::Position)
            );
            gl::ScopedVertexAttribArray normals(
                shader.get().attribute(ShaderRegistry::Attributes::Normal)
            );
            mesh->render(positions.get(), -1, normals.get(), -1);
        }
    }

    restoreMeshDecalState();
}

void renderBackgroundSkyboxLayers(
    const glm::mat4& projection,
    const glm::mat4& view,
    float scale,
    const std::vector<BackgroundSkyboxLayer>& layers)
{
    if (isHeadless() || layers.empty())
        return;

    bool has_active_layer = false;
    for (const auto& layer : layers)
    {
        if (layer.active && !layer.texture.empty() && layer.alpha > 0.0f)
        {
            has_active_layer = true;
            break;
        }
    }
    if (!has_active_layer)
        return;

    static sp::Shader* cached_shader = nullptr;
    static int32_t projection_location = -1;
    static int32_t view_location = -1;
    static int32_t texture_location = -1;
    static int32_t color_location = -1;
    static int32_t position_attribute = -1;
    static int32_t texcoords_attribute = -1;

    sp::Shader* shader = ShaderManager::getShader("shaders/skyboxLayer");
    if (!shader)
        return;

    if (cached_shader != shader)
    {
        shader->bind();
        projection_location = shader->getUniformLocation("u_projection");
        view_location = shader->getUniformLocation("u_view");
        texture_location = shader->getUniformLocation("u_textureMap");
        color_location = shader->getUniformLocation("u_color");
        position_attribute = shader->getAttributeLocation("a_position");
        texcoords_attribute = shader->getAttributeLocation("a_texcoords");
        cached_shader = shader;
    }

    static gl::Buffers<2> buffers;
    static bool index_buffer_initialized = false;
    if (!index_buffer_initialized)
    {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
        constexpr uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, GL_NONE);
        index_buffer_initialized = true;
    }

    struct Vertex
    {
        glm::vec3 position;
        glm::vec2 uv;
    };

    shader->bind();
    glUniformMatrix4fv(projection_location, 1, GL_FALSE, glm::value_ptr(projection));
    glUniformMatrix4fv(view_location, 1, GL_FALSE, glm::value_ptr(view));
    glUniform1i(texture_location, 0);

    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    for (const auto& layer : layers)
    {
        if (!layer.active || layer.texture.empty() || layer.alpha <= 0.0f)
            continue;
        if (layer.face < 0 || layer.face > 5)
            continue;
        if (layer.half_size.x <= 0.0f || layer.half_size.y <= 0.0f)
            continue;

        sp::Texture* texture = textureManager.getTexture(layer.texture);
        if (!texture)
            continue;

        const float min_u = layer.center.x - layer.half_size.x;
        const float max_u = layer.center.x + layer.half_size.x;
        const float min_v = layer.center.y - layer.half_size.y;
        const float max_v = layer.center.y + layer.half_size.y;

        const float u0 = std::clamp(min_u, 0.0f, 1.0f);
        const float u1 = std::clamp(max_u, 0.0f, 1.0f);
        const float v0 = std::clamp(min_v, 0.0f, 1.0f);
        const float v1 = std::clamp(max_v, 0.0f, 1.0f);
        if (u0 >= u1 || v0 >= v1)
            continue;

        const float tex_u0 = std::clamp((u0 - min_u) / (max_u - min_u), 0.0f, 1.0f);
        const float tex_u1 = std::clamp((u1 - min_u) / (max_u - min_u), 0.0f, 1.0f);
        const float tex_v0 = std::clamp((v0 - min_v) / (max_v - min_v), 0.0f, 1.0f);
        const float tex_v1 = std::clamp((v1 - min_v) / (max_v - min_v), 0.0f, 1.0f);

        std::array<Vertex, 4> vertices{{
            {skyboxFaceUVToPosition(layer.face, {u0, v0}) * scale, {tex_u0, tex_v0}},
            {skyboxFaceUVToPosition(layer.face, {u1, v0}) * scale, {tex_u1, tex_v0}},
            {skyboxFaceUVToPosition(layer.face, {u1, v1}) * scale, {tex_u1, tex_v1}},
            {skyboxFaceUVToPosition(layer.face, {u0, v1}) * scale, {tex_u0, tex_v1}},
        }};

        glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
        glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices.data(), GL_STREAM_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);

        texture->bind();
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glUniform4f(color_location, 1.0f, 1.0f, 1.0f, std::clamp(layer.alpha, 0.0f, 1.0f));

        gl::ScopedVertexAttribArray positions(position_attribute);
        gl::ScopedVertexAttribArray texcoords(texcoords_attribute);
        glVertexAttribPointer(
            positions.get(),
            3,
            GL_FLOAT,
            GL_FALSE,
            sizeof(Vertex),
            reinterpret_cast<GLvoid*>(offsetof(Vertex, position))
        );
        glVertexAttribPointer(
            texcoords.get(),
            2,
            GL_FLOAT,
            GL_FALSE,
            sizeof(Vertex),
            reinterpret_cast<GLvoid*>(offsetof(Vertex, uv))
        );

        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, nullptr);
    }

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, GL_NONE);
    glBindBuffer(GL_ARRAY_BUFFER, GL_NONE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
}
}
