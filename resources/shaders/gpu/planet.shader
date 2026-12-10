[vertex]
#version 450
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

// Per-vertex outputs
layout(location = 0) out vec3 v_normal;
layout(location = 1) out vec2 v_texcoords;
layout(location = 2) out float v_distance;

void main()
{
    v_normal = normalize((u_model * vec4(a_normal, 0.)).xyz);
    vec4 modelview_position = u_view * u_model * vec4(a_position, 1.);
    v_distance = length(modelview_position.xyz);

    v_texcoords = a_texcoords;
    gl_Position = u_projection * modelview_position;
}

[fragment]
#version 450
// Program inputs
layout(set = 2, binding = 0) uniform sampler2D u_baseMap;
layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_specularLightDirection;
    vec4 u_color;
    vec4 u_atmosphereColor;
    vec4 u_fogColor;
    float u_fogDistance;
    float u_time;
    float _pad0;
    float _pad1;
};

// Per-fragment inputs
layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec2 v_texcoords;
layout(location = 2) in float v_distance;

layout(location = 0) out vec4 o_color;

void main()
{
    float intensity = max(0.0, dot(u_specularLightDirection.xyz, v_normal));

    vec3 base = texture(u_baseMap, v_texcoords.st).rgb;

    o_color = vec4((base * intensity) + (u_atmosphereColor.rgb * (1.0 - intensity)), u_color.a);

    if (u_fogDistance > 0.0)
    {
        float color_fog = mix(1.0, clamp(1.0 - v_distance / u_fogDistance, 0.0, 1.0), u_fogColor.a);
        o_color.rgb = mix(u_fogColor.rgb, o_color.rgb, color_fog);
    }
}
