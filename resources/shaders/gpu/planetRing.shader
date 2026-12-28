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
layout(set = 2, binding = 0) uniform sampler2D u_profile;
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

    // Cached radial profile generated when ring band parameters change.
    vec2 profile = texture(u_profile, vec2(t, 0.5)).rg;
    float band = profile.g;
    float alpha = clamp(u_opacity, 0.0, 1.0) * profile.r * edge;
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
