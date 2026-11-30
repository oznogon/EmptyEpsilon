[vertex]
#version 450
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_model;
    mat4 u_view;
    mat4 u_projection;
};

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_texcoords;

layout(location = 0) out vec2 v_fragtexcoords;

void main()
{
    v_fragtexcoords = a_texcoords;
    gl_Position = u_projection * u_view * u_model * vec4(a_position, 1.0);
}

[fragment]
#version 450
layout(set = 2, binding = 0) uniform sampler2D u_textureMap;
layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_color;
};

layout(location = 0) in vec2 v_fragtexcoords;

layout(location = 0) out vec4 o_color;

void main()
{
    o_color = texture(u_textureMap, v_fragtexcoords.st) * u_color;
    o_color.rgb *= u_color.a;
}
