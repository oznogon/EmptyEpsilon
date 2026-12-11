[vertex]
#version 450
// Four additive non-billboard flame planes plus an axial glow stack.
// +X toward the nozzle, flame extends to x = -1 by default, scaled by input.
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
layout(location = 4) out vec3 v_axis;

void main()
{
    vec4 view_position = u_view * u_model * vec4(a_position, 1.0);
    mat3 normal_matrix = transpose(inverse(mat3(u_view * u_model)));

    v_uv = a_texcoords;
    v_view_position = view_position.xyz;
    v_normal = normalize(normal_matrix * a_normal);
    v_height = clamp(-a_position.x, 0.0, 1.0);
    v_axis = normalize(mat3(u_view * u_model) * vec3(1.0, 0.0, 0.0));

    gl_Position = u_projection * view_position;
}

[fragment]
#version 450
// u_color.a key
// 0 = flame planes, visible from most angles
// 1 = axial glow quads, visible looking down the exhaust axis
layout(set = 2, binding = 0) uniform sampler2D u_noise; // generic perlin noise texture
layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_color;
    float u_time;
    float u_power;
    float u_opacity;
    float u_orthographic;
};

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec3 v_view_position;
layout(location = 2) in vec3 v_normal;
layout(location = 3) in float v_height;
layout(location = 4) in vec3 v_axis;

layout(location = 0) out vec4 o_color;

void main()
{
    float alpha;

    vec3 normal = normalize(v_normal);
    vec3 view_direction = u_orthographic > 0.5
        ? vec3(0.0, 0.0, 1.0)
        : normalize(-v_view_position);
    float axial = abs(dot(normalize(v_axis), view_direction));

    if (u_color.a < 0.5)
    {
        // Flame planes are length gradients with scrolling noise texture and
        // soft edges, locked to no more than least 50% fade by angle.
        float across = v_uv.y * 2.0 - 1.0;
        float edge_soft = smoothstep(1.0, 0.12, abs(across));

        vec2 noise_uv = vec2(v_uv.y * 0.72, v_height * 1.35 - u_time * 0.85);
        float noise = texture(u_noise, noise_uv).r;
        float gradient = clamp(pow(v_height, 1.35) + noise * 0.16, 0.0, 1.0);
        alpha = (1.0 - gradient) * edge_soft;

        // Fade in from the nozzle over the first 5% of the flame length to try
        // to hide the quad planes.
        alpha *= smoothstep(0.0, 0.05, v_height);

        float facing = 0.5 + 0.5 * abs(dot(normal, view_direction));
        alpha *= facing;

        // Crossfade toward the axial glow when looking down the axis.
        alpha *= mix(1.0, 0.4, smoothstep(0.7, 1.0, axial));
    }
    else
    {
        // Axial glow quads are soft radial discs and fade in on axial angles.
        float r = length(v_uv * 2.0 - 1.0);
        float edge_soft = smoothstep(1.0, 0.12, r);
        alpha = edge_soft * smoothstep(0.35, 0.95, axial);
    }

    // Fade out based on system effectiveness.
    alpha *= smoothstep(0.0, 0.12, u_power);
    alpha *= u_opacity;
    alpha = clamp(alpha, 0.0, 1.0);

    // Neon color ramp.
    float core = pow(alpha, 1.8);
    vec3 color = u_color.rgb * (0.2 + 1.6 * core);
    color = mix(color, vec3(1.0), core * core * core * 0.85);

    // Premultiplied for the additive transparent pass.
    o_color = vec4(color * alpha, alpha);
}
