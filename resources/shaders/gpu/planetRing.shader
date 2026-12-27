[vertex]
#version 450
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_model;
    mat4 u_view;
    mat4 u_projection;
};

layout(location = 0) in vec3 a_position;
layout(location = 0) out vec2 v_local;
layout(location = 1) out float v_distance;

void main()
{
    v_local = a_position.xy;
    vec4 modelview_position = u_view * u_model * vec4(a_position, 1.0);
    v_distance = length(modelview_position.xyz);
    gl_Position = u_projection * modelview_position;
}

[fragment]
#version 450
layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_color;
    vec4 u_fogColor;
    float u_fogDistance;
    float u_innerRadius;
    float u_bandFrequency;
    float u_bandContrast;
    float u_gaps;
    float u_opacity;
};

layout(location = 0) in vec2 v_local;
layout(location = 1) in float v_distance;
layout(location = 0) out vec4 o_color;

float hash21(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float valueNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p)
{
    float value = 0.0;
    float amplitude = 0.5;
    for (int i = 0; i < 4; i++)
    {
        value += amplitude * valueNoise(p);
        p = p * 2.03 + vec2(17.1, 9.2);
        amplitude *= 0.5;
    }
    return value;
}

void main()
{
    float r = length(v_local);
    float aa = max(fwidth(r) * 1.5, 0.0001);
    if (r >= 1.0 || r <= u_innerRadius)
        discard;
    float edge = smoothstep(u_innerRadius, u_innerRadius + aa, r)
        * (1.0 - smoothstep(1.0 - aa, 1.0, r));
    if (edge <= 0.001)
        discard;

    float t = clamp((r - u_innerRadius) / max(1.0 - u_innerRadius, 0.0001), 0.0, 1.0);

    // Radial band profile generated from 1D value noise.
    float band_coord = t * (1.0 + 39.0 * clamp(u_bandFrequency, 0.0, 1.0));
    float n = 0.65 * fbm(vec2(band_coord + 3.1, 11.7))
        + 0.35 * fbm(vec2(band_coord * 2.7 + 19.3, 5.1));
    n = clamp((n - 0.25) / 0.55, 0.0, 1.0);
    float contrast = clamp(u_bandContrast, 0.0, 1.0);
    float band = clamp(1.0 - contrast * (1.0 - n), 0.0, 1.0);

    // Smooth low-frequency gaps and edge fade.
    float gap_noise = clamp((valueNoise(vec2(t * 1.3 + 0.23, 1.0)) - 0.12) / 0.32, 0.0, 1.0);
    float gap_threshold = 0.12 + 0.6 * pow(clamp(u_gaps, 0.0, 1.0), 5.0);
    float gap_mask = smoothstep(gap_threshold, gap_threshold + 0.025, gap_noise);
    float edge_fade = smoothstep(0.0, 0.055, t) * (1.0 - smoothstep(0.945, 1.0, t));

    float profile = clamp(0.35 + 0.75 * band, 0.0, 1.0);
    float alpha = clamp(u_opacity, 0.0, 1.0) * profile * gap_mask * edge_fade * edge;
    if (alpha <= 0.001)
        discard;

    vec3 rgb = u_color.rgb * (0.68 + 0.32 * band);
    if (u_fogDistance > 0.0)
    {
        float color_fog = mix(1.0, clamp(1.0 - v_distance / u_fogDistance, 0.0, 1.0), u_fogColor.a);
        rgb = mix(u_fogColor.rgb, rgb, color_fog);
    }
    o_color = vec4(rgb, u_color.a * alpha);
}
