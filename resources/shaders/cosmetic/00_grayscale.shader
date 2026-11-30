// Port of https://www.shadertoy.com/view/4tlyDN by aureliendrouet
// This work is licensed under a Creative Commons Attribution-NonCommercial-ShareAlike 3.0 Unported License. 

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
    vec2 u_screenSize;
    vec2 _pad;
};

layout(location = 0) in vec2 v_texcoords;
layout(location = 0) out vec4 o_color;



void main()
{
    vec4 tex = texture(u_texture, v_texcoords);
    float gray = 0.2126 * tex.r + 0.7152 * tex.g + 0.0722 * tex.b;
    // gray
    o_color = vec4(gray, gray, gray, 1.0);
    // green
    // o_color = vec4(0.0, gray, 0.0, 1.0);
}
