#pragma once

#include "featureDefs.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <type_traits>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <glm/mat4x4.hpp>

namespace ShaderRegistry
{
    // Lights position, expressed as offset from the camera (world space).
    constexpr glm::vec3 ambient_light_offset{ 20000.f, 20000.f, 20000.f };
    constexpr glm::vec3 specular_light_offset{ 0.f, 0.f, 0.f };

    enum class Shaders
    {
        Basic = 0,
        BasicColor,
        Billboard,
        Object,
        ObjectIllumination,
        ObjectSpecular,
        ObjectSpecularIllumination,
        ObjectNormal,
        ObjectIlluminationNormal,
        ObjectSpecularNormal,
        ObjectSpecularIlluminationNormal,
        Planet,
        Shield,
        Explosion,
        Decal,

        Count
    };

    using Shaders_t = std::underlying_type<Shaders>::type;

    enum class Uniforms : uint8_t
    {
        Color = 0,
        Projection,
        Model,
        View,
        CameraPosition,
        AtmosphereColor,
        IlluminationModulation,

        TextureMap,
        BaseMap,
        SpecularMap,
        IlluminationMap,
        NormalMap,

        AmbientLightDirection,
        SpecularLightDirection,

        FogColor,
        FogDistance,
        Time,

        DecalCount,
        DecalTransform,
        DecalMap0,
        DecalMap1,

        Count
    };

    using Uniforms_t = std::underlying_type<Uniforms>::type;

    enum class Attributes : uint8_t
    {
        Position = 0,
        Texcoords,
        Normal,
        Tangent,

        Count
    };

    enum class Textures : uint8_t
    {
        BaseMap = 0,
        TextureMap = 0,
        SpecularMap = 1,
        IlluminationMap = 2,
        NormalMap = 3
    };

    constexpr uint32_t textureIndex(Textures unit) { return uint32_t(unit); }

    using Attributes_t = std::underlying_type<Attributes>::type;

    void updateProjectionView(std::optional<std::reference_wrapper<const glm::mat4>> projection, std::optional<std::reference_wrapper<const glm::mat4>> view, float time = 0.0f);
    // Convert a GLM projection to the active target's clip-space convention.
    // On most platforms this is reversed-Z clip on 32-bit float depth targets,
    // and on WASM also WebGPU's opposite Y direction.
    // Call before handing a projection to a Gpu3D draw that doesn't go through
    // updateProjectionView().
    glm::mat4 toClipSpaceProjection(glm::mat4 projection);
    glm::mat4 getActiveView();
    glm::mat4 getActiveProjection();
    glm::vec3 getActiveCamera();
    glm::vec3 getActiveCameraForward();
    // strength scales the fog effect itself (0 = no fog), so fog can ramp
    // in gradually instead of jumping when it first enables. It travels in
    // the alpha channel of the fog color uniform, which shaders otherwise
    // ignore.
    void setFog(glm::vec3 color, float distance, float strength = 1.0f);
    glm::vec3 getFogColor();
    float getFogDistance();
    float getFogStrength();
}
