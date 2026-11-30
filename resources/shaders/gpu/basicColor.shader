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

void main()
{
    gl_Position = u_projection * u_view * u_model * vec4(a_position, 1.0);
}

[fragment]
#version 450
// Program inputs
layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_color;
};

layout(location = 0) out vec4 o_color;

void main()
{
    o_color = u_color;
}
