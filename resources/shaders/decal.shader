[vertex]
uniform mat4 u_model;
uniform mat4 u_view;
uniform mat4 u_projection;

attribute vec3 a_position;
attribute vec3 a_normal;

varying vec3 v_world_position;
varying vec3 v_world_normal;
varying float v_distance;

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
uniform vec3 u_ambientLightDirection;
uniform vec3 u_fogColor;
uniform float u_fogDistance;

uniform int u_decalCount;
// Each matrix maps a world position into decal space:
//   x/y: decal texture coordinates in [0, 1]
//   z:   signed distance from the decal plane, normalised by thickness
//   w:   decal opacity
uniform mat4 u_decalTransform[2];

uniform sampler2D u_decalMap0;
uniform sampler2D u_decalMap1;

varying vec3 v_world_position;
varying vec3 v_world_normal;
varying float v_distance;

#define APPLY_DECAL(I, MAP) \
{ \
    vec4 local = u_decalTransform[I] * vec4(v_world_position, 1.0); \
    vec3 decal_normal = normalize(vec3( \
        u_decalTransform[I][0][2], \
        u_decalTransform[I][1][2], \
        u_decalTransform[I][2][2])); \
    if (abs(local.z) <= 1.0 \
        && local.x >= 0.0 && local.x <= 1.0 \
        && local.y >= 0.0 && local.y <= 1.0 \
        && dot(normalize(v_world_normal), decal_normal) >= 0.1) \
    { \
        vec4 decal = texture2D(MAP, local.xy); \
        float decal_alpha = decal.a * local.w; \
        premultiplied = decal.rgb * decal_alpha + premultiplied * (1.0 - decal_alpha); \
        alpha = decal_alpha + alpha * (1.0 - decal_alpha); \
    } \
}

void main()
{
    vec3 premultiplied = vec3(0.0);
    float alpha = 0.0;

    if (u_decalCount > 0) APPLY_DECAL(0, u_decalMap0);
    if (u_decalCount > 1) APPLY_DECAL(1, u_decalMap1);

    if (alpha <= 0.0001) discard;

    float intensity = max(0.1, dot(u_ambientLightDirection, normalize(v_world_normal)));
    premultiplied *= intensity;

    if (u_fogDistance > 0.0)
    {
        float color_fog = clamp(1.0 - v_distance / u_fogDistance, 0.0, 1.0);
        premultiplied = mix(u_fogColor * alpha, premultiplied, color_fog);
    }

    gl_FragColor = vec4(premultiplied, alpha);
}
