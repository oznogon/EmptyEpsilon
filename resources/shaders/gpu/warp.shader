[vertex]
#version 450
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec2 a_texcoords;

layout(location = 0) out vec2 v_texcoords;

void main()
{
    v_texcoords = a_texcoords;
    gl_Position = vec4(a_position, 0.0, 1.0);
}

[fragment]
#version 450
layout(set = 2, binding = 0) uniform sampler2D u_texture;
layout(set = 3, binding = 0) uniform FragUBO
{
    float u_amount;
    float _pad0;
    float _pad1;
    float _pad2;
};

layout(location = 0) in vec2 v_texcoords;

layout(location = 0) out vec4 o_color;

void main(void) {
    vec2 coord = v_texcoords;
    vec2 cen = vec2(0.5, 0.5) - coord;
    vec2 mcen = u_amount*log(length(cen) * 0.5 + 0.75)*normalize(cen);
    o_color = vec4(texture(u_texture, v_texcoords+mcen).rgb, 1.0);
}
