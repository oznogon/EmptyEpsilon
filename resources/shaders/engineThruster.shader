// Cone/shader engine emitter

[vertex]
uniform mat4 u_projection;
uniform mat4 u_view;
uniform mat4 u_model;
uniform mat3 u_normal_matrix;

attribute vec3 a_position;
attribute vec3 a_normal;
attribute vec2 a_texcoords;

varying vec2 v_uv;
varying vec3 v_view_position;
varying vec3 v_normal;
varying float v_height;

void main()
{
    vec4 view_position = u_view * u_model * vec4(a_position, 1.0);

    v_uv = a_texcoords;
    v_view_position = view_position.xyz;
    v_normal = normalize(u_normal_matrix * a_normal);
    v_height = clamp(-a_position.x, 0.0, 1.0);

    gl_Position = u_projection * view_position;
}

[fragment]
uniform sampler2D u_noise; // generic perlin noise texture
uniform vec3 u_color;
uniform float u_time;
uniform float u_power;
uniform float u_opacity;

varying vec2 v_uv;
varying vec3 v_view_position;
varying vec3 v_normal;
varying float v_height;

void main()
{
    // Scroll noise texture along the cone toward the tip
    vec2 noise_uv = vec2(v_uv.x * 2.0 + u_time * 0.035, v_uv.y * 0.72 - u_time * 0.85);
    float noise = texture2D(u_noise, noise_uv).r;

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
    vec3 color = u_color * (0.2 + 1.6 * core);
    color = mix(color, vec3(1.0), core * core * core * 0.85);

    // Premultiplied for the additive transparent pass
    gl_FragColor = vec4(color * alpha, alpha);
}
