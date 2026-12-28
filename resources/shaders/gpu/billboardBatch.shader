[vertex]
#version 450
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_view;
    mat4 u_projection;
    float u_fogDistance;
    float u_fogStrength;
    float _pad1;
    float _pad2;
    vec4 u_proximityFade;
};

layout(location = 0) in vec3 a_center;
layout(location = 1) in vec2 a_corner;
layout(location = 2) in vec2 a_texcoords;
layout(location = 3) in vec4 a_params;
layout(location = 4) in vec2 a_proximityFade;

layout(location = 0) out vec2 v_texcoords;
layout(location = 1) out vec4 v_data;

void main()
{
    v_texcoords = a_texcoords;
    vec4 modelview_pos = u_view * vec4(a_center, 1.0);
    float dist = length(modelview_pos.xyz);
    float size = a_params.x;
    float light = a_params.w;
    float near_fade;
    if (a_proximityFade.y > 0.0)
        near_fade = clamp((dist - a_proximityFade.x) / max(a_proximityFade.y - a_proximityFade.x, 1.0), 0.0, 1.0);
    else
        near_fade = clamp(dist / 400.0, 0.0, 1.0);
    float fog_factor = 1.0;
    if (u_fogDistance > 0.0 && dist > 1000.0)
    {
        float alpha_range = max(u_fogDistance - 1000.0, 200.0);
        float alpha_factor = clamp(1.0 - (dist - 1000.0) / alpha_range, 0.0, 1.0);
        fog_factor = mix(1.0, mix(alpha_factor, 1.0, light), u_fogStrength);
    }
    v_data = vec4(a_params.y, light, near_fade, a_params.z * near_fade * fog_factor);
    gl_Position = u_projection * (modelview_pos + vec4(a_corner * size, 0.0, 0.0));
}

[fragment]
#version 450
layout(set = 2, binding = 0) uniform sampler2D u_textureMap;

layout(location = 0) in vec2 v_texcoords;
layout(location = 1) in vec4 v_data;

layout(location = 0) out vec4 o_color;

void main()
{
    vec4 tex = texture(u_textureMap, v_texcoords.st);
    if (tex.a < 0.02)
        discard;
    float alpha = tex.a * v_data.w;
    vec3 final_rgb = tex.rgb * (v_data.x + v_data.y * 0.5) * (tex.a * v_data.z);
    o_color = vec4(final_rgb, alpha);
}
