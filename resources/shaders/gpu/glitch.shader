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
    float u_magtitude;
    float u_delta;
    float _pad0;
    float _pad1;
};

layout(location = 0) in vec2 v_texcoords;

layout(location = 0) out vec4 o_color;

void main(void) {
    vec2 coord = v_texcoords;
    float rx = 1.0/1024.0 * u_magtitude * sin(coord.y * 10.0 + u_delta) * clamp(tan(coord.y * 12.0 + u_delta), -2.0, 2.0) * sin(coord.y * 50.0 + u_delta);
    float gx = 1.0/1024.0 * u_magtitude * sin(coord.y * 1.0 + u_delta) * clamp(tan(coord.y * 30.0 + u_delta), -2.0, 2.0) * sin(coord.y * 23.0 + u_delta);
    float bx = 1.0/1024.0 * u_magtitude * sin(coord.y * 4.0 + u_delta) * clamp(tan(coord.y * 14.0 + u_delta), -2.0, 2.0) * sin(coord.y * 42.0 + u_delta);

    o_color.r = texture(u_texture, coord + vec2(rx, 0)).r;
    o_color.g = texture(u_texture, coord + vec2(gx, 0)).g;
    o_color.b = texture(u_texture, coord + vec2(bx, 0)).b;
    o_color.a = 1.0;
}
