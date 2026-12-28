[vertex]
#version 450
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_model;
    mat4 u_view;
    mat4 u_projection;
    vec4 u_color;
    float u_rotation;
    float u_face_camera;
    float _pad1;
    float _pad2;
};

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_texcoords;

layout(location = 0) out vec2 v_texcoords;
layout(location = 1) out float v_distance;

void main()
{
    // Texture V increases downward, while world +Y is up.
    vec2 corner = vec2(a_texcoords.x - 0.5, 0.5 - a_texcoords.y);
    float c = cos(u_rotation);
    float s = sin(u_rotation);
    vec2 rotated = vec2(c * corner.x - s * corner.y, s * corner.x + c * corner.y);
    // Rotate the quad only. Rotating the texture coordinates as well cancels
    // the rotation visually and makes the quad corners sample outside the
    // texture, which repeats wrapped cloud fragments with repeat sampling.
    v_texcoords = a_texcoords;
    vec4 modelview_pos = u_view * u_model * vec4(a_position, 1.0);
    v_distance = length(modelview_pos.xyz);
    vec3 offset = vec3(rotated * u_color.a, 0.0);
    if (u_face_camera > 0.5)
    {
        bool orthographic = abs(u_projection[3][3]) > 0.5;
        vec3 to_camera = vec3(0.0, 0.0, 1.0);
        if (!orthographic && length(modelview_pos.xyz) > 0.001)
            to_camera = normalize(-modelview_pos.xyz);
        vec3 right = cross(vec3(0.0, 1.0, 0.0), to_camera);
        if (length(right) < 0.001)
            right = vec3(1.0, 0.0, 0.0);
        right = normalize(right);
        vec3 up = normalize(cross(to_camera, right));
        offset = right * rotated.x * u_color.a + up * rotated.y * u_color.a;
    }
    gl_Position = u_projection * (modelview_pos + vec4(offset, 0.0));
}

[fragment]
#version 450
layout(set = 2, binding = 0) uniform sampler2D u_textureMap;
layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_color;
    vec4 u_fogColor;
    float u_fogDistance;
    float u_lightIntensity;
    vec4 u_proximityFade;
};

layout(location = 0) in vec2 v_texcoords;
layout(location = 1) in float v_distance;

layout(location = 0) out vec4 o_color;

void main()
{
    vec4 tex = texture(u_textureMap, v_texcoords.st);
    if (tex.a < 0.02)
        discard;
    float near_fade;
    if (u_proximityFade.y > 0.0)
        near_fade = clamp((v_distance - u_proximityFade.x) / max(u_proximityFade.y - u_proximityFade.x, 1.0), 0.0, 1.0);
    else
        near_fade = clamp(v_distance / 400.0, 0.0, 1.0);
    float alpha = tex.a * u_color.g * near_fade;
    vec3 final_rgb = tex.rgb * (u_color.r + u_lightIntensity * 0.5) * (tex.a * near_fade);
    o_color = vec4(final_rgb, alpha);

    if (u_fogDistance > 0.0)
    {
        if (v_distance > 1000.0)
        {
            float alpha_range = max(u_fogDistance - 1000.0, 200.0);
            float alpha_factor = clamp(1.0 - (v_distance - 1000.0) / alpha_range, 0.0, 1.0);
            alpha_factor = mix(1.0, mix(alpha_factor, 1.0, u_lightIntensity), u_fogColor.a);
            o_color.a *= alpha_factor;
        }
    }
}
