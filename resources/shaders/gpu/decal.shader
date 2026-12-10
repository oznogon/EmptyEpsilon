[vertex]
#version 450
// World-space decal projection onto a mesh surface.
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_model;
    mat4 u_view;
    mat4 u_projection;
};

layout(location = 0) in vec3 a_position;
layout(location = 2) in vec3 a_normal;

layout(location = 0) out vec3 v_world_position;
layout(location = 1) out vec3 v_world_normal;
layout(location = 2) out float v_distance;

void main()
{
    vec4 world_position = u_model * vec4(a_position, 1.0);
    v_world_position = world_position.xyz;
    v_world_normal = normalize((u_model * vec4(a_normal, 0.0)).xyz);

    vec4 modelview_position = u_view * world_position;
    v_distance = length(modelview_position.xyz);
    gl_Position = u_projection * modelview_position;
}

[fragment]
#version 450
// World-space decal projection onto a mesh surface.
layout(set = 2, binding = 0) uniform sampler2D u_decalMap;
layout(set = 3, binding = 0) uniform FragUBO
{
    mat4 u_decalTransform;
    vec4 u_ambientLightDirection;
    vec4 u_fogColor;
    float u_fogDistance;
    float _pad0;
    float _pad1;
    float _pad2;
};

layout(location = 0) in vec3 v_world_position;
layout(location = 1) in vec3 v_world_normal;
layout(location = 2) in float v_distance;

layout(location = 0) out vec4 o_color;

void main()
{
    vec4 local = u_decalTransform * vec4(v_world_position, 1.0);
    vec3 decal_normal = normalize(vec3(
        u_decalTransform[0][2],
        u_decalTransform[1][2],
        u_decalTransform[2][2]));

    vec3 premultiplied = vec3(0.0);
    float alpha = 0.0;
    if (abs(local.z) <= 1.0
        && local.x >= 0.0 && local.x <= 1.0
        && local.y >= 0.0 && local.y <= 1.0
        && dot(normalize(v_world_normal), decal_normal) >= 0.1)
    {
        // Explicit LOD avoids WGSL's uniform-control-flow requirement for
        // implicit derivatives inside this conditional.
        vec4 decal = textureLod(u_decalMap, local.xy, 0.0);
        float decal_alpha = decal.a * local.w;
        premultiplied = decal.rgb * decal_alpha;
        alpha = decal_alpha;
    }

    if (alpha <= 0.0001)
        discard;

    float intensity = max(0.1, dot(u_ambientLightDirection.xyz, normalize(v_world_normal)));
    premultiplied *= intensity;

    if (u_fogDistance > 0.0)
    {
        float color_fog = mix(1.0, clamp(1.0 - v_distance / u_fogDistance, 0.0, 1.0), u_fogColor.a);
        premultiplied = mix(u_fogColor.rgb * alpha, premultiplied, color_fog);
    }

    o_color = vec4(premultiplied, alpha);
}
