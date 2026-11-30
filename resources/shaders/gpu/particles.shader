[vertex]
#version 450
// Constants

// Program inputs
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_projection;
    mat4 u_view;
};

// Per-vertex inputs
layout(location = 0) in vec3 a_center;
layout(location = 1) in vec2 a_texcoords;
layout(location = 2) in vec3 a_color;
layout(location = 3) in float a_size;

// Per-vertex outputs
layout(location = 0) out vec3 v_color;
layout(location = 1) out vec2 v_texcoords;

void main()
{
    vec4 viewspace_center = u_view * vec4(a_center, 1.0);
    vec4 viewspace_halfextents = vec4(a_texcoords.x - .5, a_texcoords.y - .5, 0., 0.) * a_size;

    // Outputs to fragment shader
    gl_Position = u_projection * (viewspace_center + viewspace_halfextents);
    v_texcoords = a_texcoords;
    v_color = a_color;
}

[fragment]
#version 450
// Program inputs
layout(set = 2, binding = 0) uniform sampler2D u_textureMap;

// Per-fragment inputs
layout(location = 0) in vec3 v_color;
layout(location = 1) in vec2 v_texcoords;

layout(location = 0) out vec4 o_color;

void main()
{
    vec4 tex = texture(u_textureMap, v_texcoords.st);
    float alpha = tex.a * max(v_color.r, max(v_color.g, v_color.b));
    o_color = vec4(tex.rgb * v_color, alpha);
}
