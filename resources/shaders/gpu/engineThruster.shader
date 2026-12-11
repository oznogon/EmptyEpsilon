[vertex]
#version 450
// Cone/shader engine emitter.
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_model;
    mat4 u_view;
    mat4 u_projection;
};

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_texcoords;
layout(location = 2) in vec3 a_normal;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec3 v_view_position;
layout(location = 2) out vec3 v_normal;
layout(location = 3) out float v_height;

void main()
{
    vec4 view_position = u_view * u_model * vec4(a_position, 1.0);
    mat3 normal_matrix = transpose(inverse(mat3(u_view * u_model)));

    v_uv = a_texcoords;
    v_view_position = view_position.xyz;
    v_normal = normalize(normal_matrix * a_normal);
    v_height = clamp(-a_position.x, 0.0, 1.0);

    gl_Position = u_projection * view_position;
}

[fragment]
#version 450
// Cone/shader engine emitter.
layout(set = 2, binding = 0) uniform sampler2D u_noise; // generic perlin noise texture
layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_color;
    float u_time;
    float u_power;
    float u_opacity;
    float _pad0;
};

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec3 v_view_position;
layout(location = 2) in vec3 v_normal;
layout(location = 3) in float v_height;

layout(location = 0) out vec4 o_color;

void main()
{
    // Scroll noise texture along the cone toward the tip
    vec2 noise_uv = vec2(v_uv.x * 2.0 + u_time * 0.035, v_uv.y * 0.72 - u_time * 0.85);
    float noise = texture(u_noise, noise_uv).r;

    // Also dissolve using the noise
    float gradient = clamp(pow(v_height, 1.35) + noise * 0.16, 0.0, 1.0);
    float alpha = 1.0 - gradient;

    // Fresnel edges
    vec3 normal = normalize(v_normal);
    vec3 view_direction = normalize(-v_view_position);
    // Draw only the far side of the cone.
    if (dot(normal, view_direction) > 0.0)
        discard;
    float edge = pow(1.0 - abs(dot(normal, view_direction)), 2.0);
    alpha *= pow(clamp(1.0 - edge, 0.0, 1.0), 1.15);

    // Fade in from the nozzle
    alpha *= smoothstep(0.0, 0.1, v_height);
    // Fade out based on system effectiveness
    alpha *= smoothstep(0.0, 0.12, u_power);
    alpha *= u_opacity;
    alpha = clamp(alpha, 0.0, 1.0);

    // Neon color ramp
    float core = pow(alpha, 1.8);
    vec3 color = u_color.rgb * (0.2 + 1.6 * core);
    color = mix(color, vec3(1.0), core * core * core * 0.85);

    // Premultiplied for the additive transparent pass
    o_color = vec4(color * alpha, alpha);
}
