[vertex]
#version 450
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_model;
    mat4 u_view;
    mat4 u_projection;
    float shellOffset;
};

layout(location = 0) in vec3 a_position;
layout(location = 2) in vec3 a_normal;
layout(location = 1) in vec2 a_texcoords;

layout(location = 0) out vec3 v_fragnormal;
layout(location = 1) out vec2 v_fragtexcoords;
layout(location = 2) out vec3 v_fragposition;

void main()
{
    // Displace vertex along normal to create shell effect
    vec3 displacedPos = a_position + a_normal * shellOffset;

    vec4 worldpos = u_model * vec4(displacedPos, 1.0);
    v_fragnormal = normalize((u_model * vec4(a_normal, 0.0)).xyz);
    v_fragposition = worldpos.xyz;

    v_fragtexcoords = a_texcoords;

    gl_Position = u_projection * u_view * worldpos;
}

[fragment]
#version 450
layout(set = 2, binding = 0) uniform sampler2D u_textureMap;
layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_color;
    vec4 u_camera_position;
};

layout(location = 0) in vec3 v_fragnormal;
layout(location = 1) in vec2 v_fragtexcoords;
layout(location = 2) in vec3 v_fragposition;

layout(location = 0) out vec4 o_color;

void main()
{
    // Base texture for shield effect pattern
    vec4 baseTexture = texture(u_textureMap, v_fragtexcoords.st);

    // Consistent bright appearance regardless of viewing angle
    vec3 finalColor = baseTexture.rgb * u_color.rgb * u_color.a * 1.5;
    float finalAlpha = u_color.a * baseTexture.a;

    o_color = vec4(finalColor, finalAlpha);
}
