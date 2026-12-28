[vertex]
#version 450
//Simple per-pixel light shader.

// Program inputs
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_model;
    mat4 u_view;
    mat4 u_projection;
};

// Per-vertex inputs
layout(location = 0) in vec3 a_position;
layout(location = 2) in vec3 a_normal;
layout(location = 1) in vec2 a_texcoords;
// xyz: tangent. w: bitangent handedness.
layout(location = 3) in vec4 a_tangent;

// Per-vertex outputs
layout(location = 0) out vec3 v_normal;
layout(location = 1) out vec2 v_texcoords;
layout(location = 2) out vec4 v_tangent;
layout(location = 3) out float v_distance;

void main()
{
    v_normal = normalize((u_model * vec4(a_normal, 0.)).xyz);
    v_tangent = vec4(normalize((u_model * vec4(a_tangent.xyz, 0.)).xyz), a_tangent.w);
    vec4 modelview_position = u_view * u_model * vec4(a_position, 1.);
    v_distance = length(modelview_position.xyz);

    v_texcoords = a_texcoords;
    gl_Position = u_projection * modelview_position;
}

[fragment]
#version 450
//Simple per-pixel light shader.

// Program inputs
layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_ambientLightDirection;
    vec4 u_specularLightDirection;
    vec4 u_fogColor;
    float u_fogDistance;
    float u_time;
    float _pad0;
    float _pad1;
    vec4 u_illuminationModulation;
};

// All four sampler slots are always declared (bindings must stay contiguous:
// the Metal backend uploads samplers as range [0, sampler count), so a skipped
// binding would never receive its texture). Only the sampling is conditional.
layout(set = 2, binding = 0) uniform sampler2D u_baseMap;
layout(set = 2, binding = 1) uniform sampler2D u_specularMap;
layout(set = 2, binding = 2) uniform sampler2D u_illuminationMap;
layout(set = 2, binding = 3) uniform sampler2D u_normalMap;

// Per-fragment inputs
layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec2 v_texcoords;
layout(location = 2) in vec4 v_tangent;
layout(location = 3) in float v_distance;

layout(location = 0) out vec4 o_color;

void main()
{
    vec3 n = v_normal;
#ifdef NORMAL
    vec3 bitangent = cross(n, v_tangent.xyz) * v_tangent.w;
    mat3 TBN = mat3(normalize(v_tangent.xyz), normalize(bitangent), normalize(n));
    n = normalize(TBN * (texture(u_normalMap, v_texcoords.st).rgb * 2.0 - 1.0));
#endif
    float intensity = max(0.1, dot(u_ambientLightDirection.xyz, n));

    vec4 base = texture(u_baseMap, v_texcoords.st);
    // Sample every declared map so no sampler is dead-stripped by the shader
    // compiler; unused maps are zeroed out below and never contribute.
    vec4 illum_tex = texture(u_illuminationMap, v_texcoords.st);
    vec4 spec_tex = texture(u_specularMap, v_texcoords.st);
#ifdef ILLUMINATION
    vec4 illumination = illum_tex * u_illuminationModulation;
#else
    vec4 illumination = illum_tex * 0.0;
#endif
#ifdef SPECULAR
    float specularIntensity = min(1.0, pow(max(0.0, dot(u_specularLightDirection.xyz, n)) * 1.2, 20.0));
    vec4 specular = specularIntensity * spec_tex;
#else
    vec4 specular = spec_tex * 0.0;
#endif

    // Lighting must not alter material coverage/alpha; otherwise dark shaded
    // pixels lose opacity when meshes are composited through an offscreen
    // target (for example, the singularity pass).
    o_color.rgb = ((base.rgb - illumination.rgb) * intensity) + specular.rgb + illumination.rgb;
    o_color.a = base.a;

    if (u_fogDistance > 0.0)
    {
        float color_fog = mix(1.0, clamp(1.0 - v_distance / u_fogDistance, 0.0, 1.0), u_fogColor.a);
        o_color.rgb = mix(u_fogColor.rgb, o_color.rgb, color_fog);
    }
}
