[vertex]
#version 450
// Camera-relative static dust field with screen-space motion streaks.
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_projection;
    mat4 u_rotation;
    mat4 u_rotation_previous;
    vec4 u_camera_position;
    vec4 u_box_size;
    vec4 u_camera_delta;
    vec4 u_pixel_size_and_streaks; // xy pixel size, z min streak, w max streak
    vec4 u_near_fade;
    vec4 u_far_fade;
};

// Per-vertex inputs
layout(location = 0) in vec3 a_position;
layout(location = 1) in float a_sign_value;

layout(location = 0) out float v_distance;
layout(location = 1) out float v_fade;

void main()
{
    // Wrap a static dust seed around the CPU-driven camera.
    vec3 half_box = u_box_size.xyz * 0.5;
    vec3 relative = mod(a_position - u_camera_position.xyz + half_box, u_box_size.xyz) - half_box;
    // Apply the small camera delta in wrapped space and keep the nearest
    // periodic image. Re-wrapping the absolute previous position can pick the
    // far side of the box for a particle near an edge, which shows up as a
    // single random long streak for one frame.
    vec3 wrapped_delta = mod(u_camera_delta.xyz + half_box, u_box_size.xyz) - half_box;
    vec3 relative_previous = relative + wrapped_delta;

    // Use untranslated view rotations.
    vec4 view_pos = u_rotation * vec4(relative, 1.0);
    vec4 view_pos_previous = u_rotation_previous * vec4(relative_previous, 1.0);
    vec4 clip = u_projection * view_pos;
    vec4 clip_previous = u_projection * view_pos_previous;

    // Convert the camera's movement to a screen-space streak.
    float screen_length = 0.0;
    vec2 screen_direction = normalize(vec2(
        sin(a_position.x * 12.9898 + a_position.z * 4.1414),
        cos(a_position.y * 78.233 + a_position.x * 3.717)
    ) + vec2(0.0001, 0.0001));

    // Project the previous sample only when the particle's in front of the
    // camera for both samples. Otherwise you get long lines to/from the
    // vanishing point.
    if (clip.w > 0.05 && clip_previous.w > 0.05)
    {
        vec2 screen_delta = (clip.xy / clip.w - clip_previous.xy / clip_previous.w) / u_pixel_size_and_streaks.xy;
        screen_length = length(screen_delta);
        // WGSL has no isnan(), so fall back on a value check.
        if (screen_length > 0.0001 && screen_length == screen_length)
            screen_direction = screen_delta / screen_length;
    }

    // Cap streak length to min/max amounts.
    float streak_length = clamp(screen_length, u_pixel_size_and_streaks.z, u_pixel_size_and_streaks.w);
    vec2 offset = screen_direction * u_pixel_size_and_streaks.xy * (streak_length * 0.5) * a_sign_value;
    clip.xy += offset * clip.w;

    v_distance = length(view_pos.xyz);
    v_fade = smoothstep(u_near_fade.x, u_near_fade.y, v_distance)
        * (1.0 - smoothstep(u_far_fade.x, u_far_fade.y, v_distance));

    gl_Position = clip;
}

[fragment]
#version 450
// Shader constants
const vec4 color = vec4(0.7, 0.5, 0.35, 1.0);

layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_fogColor;
    float u_fogDistance;
    float u_time;
    float _pad0;
    float _pad1;
};

layout(location = 0) in float v_distance;
layout(location = 1) in float v_fade;

layout(location = 0) out vec4 o_color;

void main()
{
    o_color = color;

    if (u_fogDistance > 0.0)
    {
        float color_fog = mix(1.0, clamp(1.0 - v_distance / u_fogDistance, 0.0, 1.0), u_fogColor.a);
        o_color.rgb = mix(u_fogColor.rgb, o_color.rgb, color_fog);
    }

    // Fade the streak if necessary, typically near/far from camera.
    o_color.a *= v_fade;
}
