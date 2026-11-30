// Daltonize color-vision-deficiency correction for deuteranopia (reduced greens).
// Algorithm from http://www.daltonize.org/search/label/Daltonize
// Ported from the CC0 Godot shader by Vildravn:
// https://godotshaders.com/shader/colorblindness-correction-shader/
//
// Enable only one of the Protanopia/Deuteranopia/Tritanopia shaders at a time.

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
    vec3 tex = texture(u_texture, v_texcoords).rgb;

    // RGB -> LMS.
    float L = 17.8824 * tex.r + 43.5161 * tex.g + 4.11935 * tex.b;
    float M = 3.45565 * tex.r + 27.1554 * tex.g + 3.86714 * tex.b;
    float S = 0.0299566 * tex.r + 0.184309 * tex.g + 1.46709 * tex.b;

    // Deuteranopia simulation in LMS space.
    float l = L;
    float m = 0.494207 * L + 1.24827 * S;
    float s = S;

    // LMS -> RGB (the color as seen by a deuteranope).
    vec3 simulated;
    simulated.r = 0.0809444479 * l - 0.130504409 * m + 0.116721066 * s;
    simulated.g = -0.0102485335 * l + 0.0540193266 * m - 0.113614708 * s;
    simulated.b = -0.000365296938 * l - 0.00412161469 * m + 0.693511405 * s;

    // Shift the part of the color the deuteranope cannot see into visible
    // channels. This is the Daltonize.org correction matrix.
    vec3 diff = tex - simulated;
    vec3 correction;
    correction.r = 0.0;
    correction.g = diff.r * 0.7 + diff.g;
    correction.b = diff.r * 0.7 + diff.b;

    o_color = vec4(clamp(tex + correction, 0.0, 1.0), 1.0);
}
