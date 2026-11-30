[vertex]
#version 450
// Background skybox decal layer.
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_model;
    mat4 u_view;
    mat4 u_projection;
};

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_texcoords;

layout(location = 0) out vec2 v_texcoords;

void main()
{
    v_texcoords = a_texcoords;
    gl_Position = u_projection * mat4(mat3(u_view)) * u_model * vec4(a_position, 1.0);
}

[fragment]
#version 450
// Background skybox decal layer.
layout(set = 2, binding = 0) uniform sampler2D u_textureMap;
layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_color;
};

layout(location = 0) in vec2 v_texcoords;

layout(location = 0) out vec4 o_color;

void main()
{
    vec4 color = texture(u_textureMap, v_texcoords) * u_color;
    o_color = vec4(color.rgb * color.a, color.a);
}
