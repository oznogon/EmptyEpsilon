[vertex]
#version 450
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec2 a_texcoords;

layout(location = 0) out vec2 v_texcoords;

void main()
{
    v_texcoords = a_texcoords;
    gl_Position = vec4(a_position, 0.0, 1.0);
}

[fragment]
#version 450
// Screen-space black hole and wormhole pass. Background deflection uses an
// analytic point-mass lens adapted from sirxemic/Interstellar's
// wormholeFragment.glsl (MIT); the black hole accretion disk uses Interstellar's
// bounded ray-bending integration in the strong-field region.
layout(set = 2, binding = 0) uniform sampler2D u_sceneColor;
layout(set = 2, binding = 1) uniform sampler2D u_sceneDepth;
layout(set = 2, binding = 2) uniform sampler2D u_portalView0;
layout(set = 2, binding = 3) uniform sampler2D u_portalView1;
layout(set = 2, binding = 4) uniform sampler2D u_portalView2;
layout(set = 2, binding = 5) uniform sampler2D u_portalView3;
layout(set = 2, binding = 6) uniform sampler2D u_overlayColor;
layout(set = 2, binding = 7) uniform samplerCube u_skyboxGlobal;
layout(set = 2, binding = 8) uniform samplerCube u_skyboxLocal;

// Cross-reference SingularityRenderPass::MAX_SINGULARITIES and
// sp::gpu::max_singularities.
const int MAX_SINGULARITIES = 8;

layout(set = 3, binding = 0) uniform FragUBO
{
    vec4 u_cameraPosition; // xyz camera world position, w time
    vec4 u_cameraRight; // xyz right, w tan(half fov)
    vec4 u_cameraUp; // xyz up, w aspect
    vec4 u_cameraForward; // xyz forward, w near plane
    vec4 u_depthParams; // x effective far plane, y reversed depth, zw reserved
    vec4 u_counts; // x singularity count, y overlay present, zw nested portal blur
    vec4 u_backgroundParams; // x skybox blend, y has skybox, z oblique clip, w reserved
    mat4 u_inverseClipProjection;
    vec4 u_positionRadius[MAX_SINGULARITIES]; // xyz world position, w radius
    vec4 u_params[MAX_SINGULARITIES]; // x type, y lensing, zw ring inner/outer
    vec4 u_params2[MAX_SINGULARITIES]; // x brightness, y glow, z spin speed, w portal slot
};

layout(location = 0) in vec2 v_texcoords;
layout(location = 0) out vec4 o_color;

const float LIGHT_SPEED = 0.2;
const float BLACK_HOLE_STEP = 0.05;
// Cross-reference cpp constants in singularityRenderer.h.
const float BLACK_HOLE_INFLUENCE_SCALE = 13.0;
const float WORMHOLE_INFLUENCE_SCALE = 4.0;
const float BLACK_HOLE_HORIZON_SCALE = 0.93;
const float WORMHOLE_PORTAL_SCALE = 0.93;
const float WORMHOLE_LENS_STRENGTH = 0.35;
const int MAX_STEPS = 40;

float linearizeDepth(float depth)
{
    float z = depth;
    if (u_depthParams.y > 0.5)
        z = 1.0 - depth;
    float near_plane = u_cameraForward.w;
    float far_plane = u_depthParams.x;
    return (near_plane * far_plane) / max(far_plane - z * (far_plane - near_plane), 0.0001);
}

float sphereDistance(vec3 rayPosition, vec3 rayDirection, vec3 center, float radius)
{
    vec3 v = rayPosition - center;
    float p = dot(rayDirection, v);
    float d = p * p + radius * radius - dot(v, v);
    return d < 0.0 ? -1.0 : -p - sqrt(d);
}

float sphereExitDistance(vec3 rayPosition, vec3 rayDirection, vec3 center, float radius)
{
    vec3 v = rayPosition - center;
    float p = dot(rayDirection, v);
    float d = p * p + radius * radius - dot(v, v);
    return d < 0.0 ? -1.0 : -p + sqrt(d);
}

vec2 projectDirectionToUv(vec3 direction)
{
    float forward = dot(direction, u_cameraForward.xyz);
    if (forward <= 0.0001)
        return v_texcoords;
    float ndc_x = dot(direction, u_cameraRight.xyz)
        / (forward * u_cameraRight.w * u_cameraUp.w);
    float ndc_y = dot(direction, u_cameraUp.xyz)
        / (forward * u_cameraRight.w);
    return vec2(ndc_x * 0.5 + 0.5, 0.5 - ndc_y * 0.5);
}

vec3 fixSkyboxSeam(vec3 direction)
{
    vec3 ad = abs(direction);
    float ma = max(max(ad.x, ad.y), ad.z);
    float sc = 0.0;
    if (ad.x != ma) sc = max(sc, ad.x);
    if (ad.y != ma) sc = max(sc, ad.y);
    if (ad.z != ma) sc = max(sc, ad.z);
    if (sc > ma * 0.992)
    {
        float bias = ma * 0.006;
        if (ad.x == ma)
            direction.x += sign(direction.x) * bias;
        else if (ad.y == ma)
            direction.y += sign(direction.y) * bias;
        else
            direction.z += sign(direction.z) * bias;
    }
    return direction;
}

vec4 sampleSkybox(vec3 direction)
{
    vec3 cubemap_dir = fixSkyboxSeam(vec3(direction.x, direction.z, -direction.y));
    // Must explicitly specify LOD 0 for WebGPU
    vec4 global_color = textureLod(u_skyboxGlobal, cubemap_dir, 0.0);
    vec4 local_color = textureLod(u_skyboxLocal, cubemap_dir, 0.0);
    return mix(global_color, local_color, clamp(u_backgroundParams.x, 0.0, 1.0));
}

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

vec3 diskNormal()
{
    // World-space disk plane matching EmptyEpsilon's gameplay plane.
    return vec3(0.0, 0.0, 1.0);
}

vec3 accretionDiskColor(vec3 position, vec3 center, float radius, vec3 normal,
    float time, float inner_scale, float outer_scale, float brightness)
{
    vec3 rel = position - center;
    vec3 reference = abs(normal.z) > 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0);
    vec3 tangent1 = normalize(cross(reference, normal));
    vec3 tangent2 = cross(normal, tangent1);
    vec2 plane_pos = vec2(dot(rel, tangent1), dot(rel, tangent2));
    float r = length(plane_pos) / radius;
    if (r < inner_scale || r > outer_scale)
        return vec3(0.0);

    float t = clamp((r - inner_scale) / max(outer_scale - inner_scale, 0.0001), 0.0, 1.0);
    // Sample noise on the circle of directions so the pattern wraps without a
    // seam where atan() crosses +/-pi.
    vec2 radial_dir = plane_pos / max(length(plane_pos), 0.0001);
    float rotation = time * 0.35 / sqrt(max(r, 0.25));
    float cs = cos(rotation);
    float sn = sin(rotation);
    vec2 spin_dir = vec2(radial_dir.x * cs - radial_dir.y * sn,
        radial_dir.x * sn + radial_dir.y * cs);
    float log_r = log(max(r, 0.1));
    // Long streaks along the orbit plus finer radial turbulence.
    float streaks = fbm(spin_dir * 3.0 + vec2(log_r * 5.0, log_r * 2.0));
    float fine = fbm(spin_dir * 9.0 + vec2(r * 7.0, log_r * 11.0));
    float density = mix(1.0, 0.38, t) * (0.45 + 0.85 * streaks) * (0.7 + 0.55 * fine);

    vec3 hot = mix(vec3(1.0, 0.98, 0.88), vec3(1.0, 0.72, 0.34), smoothstep(0.0, 0.35, t));
    vec3 warm = vec3(1.0, 0.42, 0.12);
    vec3 cool = vec3(0.32, 0.09, 0.04);
    vec3 base = mix(hot, warm, smoothstep(0.25, 0.65, t));
    base = mix(base, cool, smoothstep(0.65, 1.0, t));
    float inner = smoothstep(0.0, 0.06, t);
    float outer = 1.0 - smoothstep(0.68, 1.0, t);
    return (base * density + hot * pow(density, 4.0) * 0.35) * inner * outer * 2.4 * brightness;
}

float traceAccretionDisk(vec3 rayPosition, vec3 rayDirection, vec3 center,
    float radius, vec3 normal, float max_t, float time,
    float inner_scale, float outer_scale, float brightness, out vec3 color)
{
    color = vec3(0.0);
    float denominator = dot(rayDirection, normal);
    if (abs(denominator) <= 0.0001)
        return -1.0;
    float t = dot(center - rayPosition, normal) / denominator;
    if (t <= 0.0 || t > max_t)
        return -1.0;
    color = accretionDiskColor(rayPosition + rayDirection * t, center, radius, normal,
        time, inner_scale, outer_scale, brightness);
    if (color.r + color.g + color.b <= 0.0001)
        return -1.0;
    return t;
}

float wormholePortalR(vec3 hit_position, vec3 center)
{
    vec3 to_camera = u_cameraPosition.xyz - center;
    if (dot(to_camera, to_camera) < 0.0001)
        to_camera = vec3(0.0, 0.0, 1.0);
    else
        to_camera = normalize(to_camera);
    vec3 reference = abs(to_camera.z) > 0.95 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0);
    vec3 right = normalize(cross(reference, to_camera));
    vec3 up = cross(to_camera, right);
    vec3 normal = normalize(hit_position - center);
    vec2 p = vec2(dot(normal, right), dot(normal, up));
    return length(p);
}

vec3 wormholePortalRimColor(float r)
{
    if (r >= 1.0)
        return vec3(0.0);
    float rim = smoothstep(0.78, 0.94, r) * (1.0 - smoothstep(0.94, 1.0, r));
    return vec3(0.55, 0.75, 1.0) * rim * 1.4;
}

vec3 wormholePortalColor(vec3 hit_position, vec3 center, float time)
{
    float r = wormholePortalR(hit_position, center);
    if (r >= 1.0)
        return vec3(0.0);
    vec3 to_camera = u_cameraPosition.xyz - center;
    if (dot(to_camera, to_camera) < 0.0001)
        to_camera = vec3(0.0, 0.0, 1.0);
    else
        to_camera = normalize(to_camera);
    vec3 reference = abs(to_camera.z) > 0.95 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0);
    vec3 right = normalize(cross(reference, to_camera));
    vec3 up = cross(to_camera, right);
    vec3 normal = normalize(hit_position - center);
    vec2 p = vec2(dot(normal, right), dot(normal, up));
    if (abs(p.x) + abs(p.y) < 0.0001)
        p = vec2(0.0001, 0.0);
    float angle = atan(p.y, p.x);
    float spin = time * 1.2;
    float swirl = 0.5 + 0.5 * sin(angle * 3.0 + r * 12.0 - spin + sin(angle * 2.0 + r * 7.0 - spin * 0.5));
    float swirl2 = 0.5 + 0.5 * sin(angle * 5.0 - r * 20.0 + spin * 1.7);
    float rings = 0.5 + 0.5 * sin(r * 26.0 - time * 4.0 + swirl * 1.5);

    vec3 deep = vec3(0.02, 0.05, 0.16);
    vec3 blue = vec3(0.10, 0.45, 0.95);
    vec3 violet = vec3(0.55, 0.25, 0.95);
    vec3 white = vec3(0.85, 0.95, 1.0);
    vec3 color = mix(deep, blue, smoothstep(0.0, 0.55, r));
    color = mix(color, violet, 0.35 * swirl);
    color += white * pow(max(0.0, rings * (0.4 + 0.3 * swirl2)), 3.0)
        * (1.0 - smoothstep(0.85, 1.0, r)) * 0.8;
    color += wormholePortalRimColor(r);
    float core = exp(-r * r * 9.0);
    color += vec3(0.4, 0.7, 1.0) * core * 0.35;
    return color;
}

vec4 samplePortalViewRaw(float slot, vec2 uv)
{
    if (slot < -0.5)
        return vec4(0.0);
    // Must explicitly specify LOD 0 for WebGPU
    if (slot < 0.5)
        return textureLod(u_portalView0, uv, 0.0);
    if (slot < 1.5)
        return textureLod(u_portalView1, uv, 0.0);
    if (slot < 2.5)
        return textureLod(u_portalView2, uv, 0.0);
    if (slot < 3.5)
        return textureLod(u_portalView3, uv, 0.0);

    return vec4(0.0);
}

vec4 samplePortalView(float slot, vec2 uv)
{
    if (slot < -0.5)
        return vec4(0.0);
    // Recursive portal views are rendered at reduced resolution; apply a
    // small warp and blur when sampling them to hide pixelation.
    if (u_counts.z > 0.0)
    {
        vec2 blur = vec2(u_counts.z, u_counts.w);
        float time = u_cameraPosition.w;
        vec2 warp = vec2(
            sin(uv.y * 47.0 + time * 1.6),
            cos(uv.x * 43.0 - time * 1.3)
        ) * (blur * 0.5);
        vec2 warped_uv = uv + warp;
        vec4 color = samplePortalViewRaw(slot, warped_uv) * 0.36;
        color += samplePortalViewRaw(slot, warped_uv + vec2(blur.x, 0.0)) * 0.16;
        color += samplePortalViewRaw(slot, warped_uv - vec2(blur.x, 0.0)) * 0.16;
        color += samplePortalViewRaw(slot, warped_uv + vec2(0.0, blur.y)) * 0.16;
        color += samplePortalViewRaw(slot, warped_uv - vec2(0.0, blur.y)) * 0.16;
        return color;
    }
    return samplePortalViewRaw(slot, uv);
}

vec3 applyAnalyticLens(vec3 ray_direction, vec3 to_center, float t_ca,
    float radius, float strength)
{
    if (t_ca <= 0.0)
        return ray_direction;
    vec3 perp = to_center - ray_direction * t_ca;
    float impact = length(perp);
    if (impact <= 0.0001)
        return ray_direction;
    vec3 bend_direction = perp / impact;
    // For a point mass, deflection is 2R/b. Keep the angle bounded so very
    // strong near-field deflection still produces a stable sample direction.
    float alpha = min(2.0 * radius * strength / max(impact, radius * 0.15), 2.6);
    return normalize(ray_direction * cos(alpha) + bend_direction * sin(alpha));
}

void main()
{
    vec2 uv = v_texcoords;
    // Must explicitly specify LOD 0 for WebGPU
    vec4 original = textureLod(u_sceneColor, uv, 0.0);
    int count = int(u_counts.x + 0.5);
    float tan_half_fov = u_cameraRight.w;
    float aspect = u_cameraUp.w;
    float time = u_cameraPosition.w;

    vec2 ndc = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    vec3 ray_dir = normalize(
        u_cameraForward.xyz
        + u_cameraRight.xyz * (ndc.x * aspect * tan_half_fov)
        + u_cameraUp.xyz * (ndc.y * tan_half_fov));
    vec3 ray_pos = u_cameraPosition.xyz;

    // Must explicitly specify LOD 0 for WebGPU
    float raw_scene_depth = textureLod(u_sceneDepth, uv, 0.0).r;
    bool is_background = false;
    float scene_ray_distance = 1e30;
    if (u_backgroundParams.z > 0.5)
    {
        vec4 view_h = u_inverseClipProjection * vec4(ndc, raw_scene_depth, 1.0);
        vec3 view_pos = view_h.xyz / max(abs(view_h.w), 0.000001) * sign(view_h.w);
        is_background = u_depthParams.y > 0.5
            ? raw_scene_depth < 0.0001
            : raw_scene_depth > 0.9999;
        if (!is_background)
            scene_ray_distance = length(view_pos);
    }
    else
    {
        float scene_depth = linearizeDepth(raw_scene_depth);
        is_background = scene_depth > u_depthParams.x * 0.999;
        scene_ray_distance = scene_depth / max(dot(ray_dir, u_cameraForward.xyz), 0.0001);
    }
    if (is_background)
        scene_ray_distance = u_depthParams.x / max(dot(ray_dir, u_cameraForward.xyz), 0.0001);
    vec3 disk_normal = diskNormal();

    vec3 layer_color[MAX_SINGULARITIES];
    float layer_distance[MAX_SINGULARITIES];
    float layer_alpha[MAX_SINGULARITIES];
    int layer_count = 0;

    // Collect local effects for every singularity. Effects are stored as
    // layers and composited in depth order instead of selecting only one
    // singularity per pixel.
    for (int i = 0; i < MAX_SINGULARITIES; i++)
    {
        if (i >= count)
            break;
        vec4 pos_radius = u_positionRadius[i];
        if (pos_radius.w <= 0.0)
            continue;
        bool is_wormhole = u_params[i].x > 0.5;
        float ring_inner_scale = max(u_params[i].z, 0.05);
        float ring_outer_scale = max(u_params[i].w, ring_inner_scale + 0.05);
        float influence_scale = is_wormhole ? WORMHOLE_INFLUENCE_SCALE
            : max(BLACK_HOLE_INFLUENCE_SCALE, ring_outer_scale * 1.02);
        vec3 center = pos_radius.xyz;
        vec3 rel = center - ray_pos;
        float depth = dot(rel, u_cameraForward.xyz);
        if (is_wormhole && depth <= u_cameraForward.w)
            continue;
        float dist = length(rel);
        float t_ca = dot(rel, ray_dir);
        float impact = sqrt(max(dist * dist - t_ca * t_ca, 0.0));
        float closest = t_ca > 0.0 ? impact : dist;
        float bound = pos_radius.w * influence_scale;
        if (closest >= bound)
            continue;

        float radius = pos_radius.w;
        float lensing_strength = max(u_params[i].y, 0.0);
        float brightness = max(u_params2[i].x, 0.0);
        float glow_strength = max(u_params2[i].y, 0.0);
        float spin_time = time * u_params2[i].z;

        if (is_wormhole)
        {
            float portal_slot = u_params2[i].w;
            bool has_portal_view = portal_slot > -0.5 && portal_slot < 3.5;
            float portal_radius = radius * WORMHOLE_PORTAL_SCALE;
            if (has_portal_view && dist <= portal_radius)
            {
                // Camera is inside the portal volume: use the far sphere
                // intersection so foreground geometry inside the volume
                // (such as the player's ship) still renders in front of the
                // portal face.
                float exit_t = sphereExitDistance(ray_pos, ray_dir, center, portal_radius);
                if (exit_t > 0.0 && exit_t <= scene_ray_distance
                    && layer_count < MAX_SINGULARITIES)
                {
                    vec4 target_view = samplePortalView(portal_slot, uv);
                    layer_color[layer_count] = target_view.rgb * brightness;
                    layer_distance[layer_count] = exit_t;
                    layer_alpha[layer_count] = 1.0;
                    layer_count++;
                }
                continue;
            }
            float portal_t = sphereDistance(ray_pos, ray_dir, center, portal_radius);
            float portal_exit_t = sphereExitDistance(ray_pos, ray_dir, center, portal_radius);
            if (portal_t > 0.0 && portal_exit_t > portal_t
                && portal_exit_t <= scene_ray_distance
                && layer_count < MAX_SINGULARITIES)
            {
                vec3 hit_position = ray_pos + ray_dir * portal_t;
                vec3 portal;
                if (has_portal_view)
                {
                    portal = samplePortalView(portal_slot, uv).rgb * brightness;
                    float r = wormholePortalR(hit_position, center);
                    portal += wormholePortalRimColor(r) * brightness;
                }
                else
                {
                    portal = wormholePortalColor(hit_position, center, spin_time) * brightness;
                }
                layer_color[layer_count] = portal;
                layer_distance[layer_count] = portal_t;
                layer_alpha[layer_count] = 1.0;
                layer_count++;
            }
            continue;
        }

        float trace_world = radius * max(ring_outer_scale * 1.02, 1.05);
        if (impact > trace_world)
            continue;

        vec3 local_ray_pos = ray_pos;
        vec3 local_ray_dir = ray_dir;
        float half_chord = sqrt(max(trace_world * trace_world - impact * impact, 0.0));
        float entry = t_ca - half_chord;
        float traveled = 0.0;
        if (entry > 0.0)
        {
            local_ray_pos += local_ray_dir * entry;
            traveled = entry;
        }

        vec3 disk_color = vec3(0.0);
        bool hit_shadow = false;
        float horizon_distance = 1e30;
        float closest_approach = 1e30;
        float nearest_disk_distance = 1e30;
        float gravity = radius * LIGHT_SPEED * LIGHT_SPEED * lensing_strength;
        for (int step = 0; step < MAX_STEPS; step++)
        {
            vec3 gravity_vector = center - local_ray_pos;
            float ray_distance = length(gravity_vector);
            closest_approach = min(closest_approach, ray_distance);
            float step_size = ray_distance - radius * BLACK_HOLE_STEP;
            if (step_size <= 0.0)
                break;

            vec3 acceleration = gravity_vector * gravity
                / max(ray_distance * ray_distance * ray_distance, 0.0001);
            if (dot(acceleration, acceleration) > LIGHT_SPEED * LIGHT_SPEED)
                acceleration = normalize(acceleration) * LIGHT_SPEED;

            local_ray_dir = normalize(local_ray_dir * LIGHT_SPEED + acceleration * step_size);
            float ray_step = LIGHT_SPEED * step_size;

            float hit_distance = sphereDistance(local_ray_pos, local_ray_dir, center,
                radius * BLACK_HOLE_HORIZON_SCALE);
            float horizon_t = (hit_distance > 0.0 && hit_distance < ray_step) ? hit_distance : 1e30;

            vec3 disk_sample;
            float disk_t = traceAccretionDisk(local_ray_pos, local_ray_dir, center, radius,
                disk_normal, min(ray_step, horizon_t), spin_time,
                ring_inner_scale, ring_outer_scale, brightness, disk_sample);
            if (disk_t > 0.0 && traveled + disk_t <= scene_ray_distance)
            {
                disk_color += disk_sample;
                nearest_disk_distance = min(nearest_disk_distance, traveled + disk_t);
            }

            if (horizon_t < 1e30)
            {
                hit_shadow = true;
                horizon_distance = traveled + horizon_t;
                break;
            }

            local_ray_pos += local_ray_dir * ray_step;
            traveled += ray_step;
            float remaining = length(center - local_ray_pos);
            if (remaining > trace_world && dot(local_ray_dir, center - local_ray_pos) < 0.0)
                break;
        }

        if (hit_shadow && horizon_distance <= scene_ray_distance)
        {
            if (layer_count < MAX_SINGULARITIES)
            {
                layer_color[layer_count] = disk_color;
                layer_distance[layer_count] = horizon_distance;
                layer_alpha[layer_count] = 1.0;
                layer_count++;
            }
            continue;
        }

        if (!hit_shadow && is_background)
        {
            float closeness = max(1.0 - closest_approach / (radius * 1.8), 0.0);
            disk_color += vec3(1.0, 0.78, 0.48) * glow_strength
                * (pow(closeness, 3.0) * 0.55 + pow(closeness, 7.0) * 0.9);
        }

        if (disk_color.r + disk_color.g + disk_color.b > 0.0001 && layer_count < MAX_SINGULARITIES)
        {
            layer_color[layer_count] = disk_color;
            if (nearest_disk_distance < 1e29)
                layer_distance[layer_count] = nearest_disk_distance;
            else
                layer_distance[layer_count] = t_ca > 0.0 ? t_ca : dist;
            layer_alpha[layer_count] = 0.0;
            layer_count++;
        }
    }

    // Composite opaque shadows/portals and emissive disk layers far-to-near.
    for (int a = 0; a < MAX_SINGULARITIES; a++)
    {
        if (a >= layer_count)
            break;
        for (int b = a + 1; b < MAX_SINGULARITIES; b++)
        {
            if (b >= layer_count)
                break;
            if (layer_distance[b] > layer_distance[a])
            {
                vec3 tmp_color = layer_color[a];
                layer_color[a] = layer_color[b];
                layer_color[b] = tmp_color;
                float tmp_distance = layer_distance[a];
                layer_distance[a] = layer_distance[b];
                layer_distance[b] = tmp_distance;
                float tmp_alpha = layer_alpha[a];
                layer_alpha[a] = layer_alpha[b];
                layer_alpha[b] = tmp_alpha;
            }
        }
    }

    // Combine background lensing from every singularity sequentially. Each
    // contribution fades smoothly to zero at its own bounds, so overlapping
    // holes do not create a circular selection mask.
    vec3 lensed_dir = ray_dir;
    for (int i = 0; i < MAX_SINGULARITIES; i++)
    {
        if (i >= count)
            break;
        vec4 pos_radius = u_positionRadius[i];
        if (pos_radius.w <= 0.0)
            continue;
        bool is_wormhole = u_params[i].x > 0.5;
        float lensing_strength = max(u_params[i].y, 0.0);
        float ring_outer_scale = max(u_params[i].w, max(u_params[i].z, 0.05) + 0.05);
        float influence_scale = is_wormhole ? WORMHOLE_INFLUENCE_SCALE
            : max(BLACK_HOLE_INFLUENCE_SCALE, ring_outer_scale * 1.02);
        vec3 rel = pos_radius.xyz - ray_pos;
        float t_ca = dot(rel, lensed_dir);
        if (t_ca <= 0.0)
            continue;
        float dist = length(rel);
        float impact = sqrt(max(dist * dist - t_ca * t_ca, 0.0));
        float bound = pos_radius.w * influence_scale;
        float norm = impact / max(bound, 0.0001);
        if (norm >= 1.0)
            continue;
        float weight = 1.0 - smoothstep(0.7, 1.0, norm);
        // Fade lensing out as the ray approaches perpendicular to the
        // singularity direction instead of cutting it off abruptly.
        float side_fade = smoothstep(0.0, 0.25 * dist, t_ca);
        float strength = (is_wormhole ? WORMHOLE_LENS_STRENGTH : 1.0)
            * lensing_strength * weight * side_fade;
        lensed_dir = applyAnalyticLens(lensed_dir, rel, t_ca, pos_radius.w, strength);
    }

    vec4 color = original;
    if (is_background)
    {
        // Sample the lensed scene color while the direction remains in view so
        // transparent background overlays such as nebula clouds are preserved.
        // Blend to the skybox near view edges and behind the camera instead of
        // clamping to screen edges, avoiding a hard seam in the lensing.
        float forward = dot(lensed_dir, u_cameraForward.xyz);
        float tan_half_fov = u_cameraRight.w;
        float aspect = u_cameraUp.w;
        float safe_forward = max(forward, 0.0001);
        vec2 ndc = vec2(
            dot(lensed_dir, u_cameraRight.xyz) / (safe_forward * tan_half_fov * aspect),
            dot(lensed_dir, u_cameraUp.xyz) / (safe_forward * tan_half_fov));
        float edge = min(min(ndc.x + 1.0, 1.0 - ndc.x),
            min(ndc.y + 1.0, 1.0 - ndc.y));
        // Keep full scene color for directions still inside the viewport,
        // including its edges. Only blend to the skybox once the lensed
        // direction leaves the view (or points behind the camera), so
        // translucent scene content such as nebula edges does not fade out.
        float scene_weight = smoothstep(-0.02, 0.0, edge)
            * smoothstep(0.02, 0.25, forward);
        // Must explicitly specify LOD 0 for WebGPU
        vec4 scene_color = textureLod(u_sceneColor,
            clamp(projectDirectionToUv(lensed_dir), vec2(0.0), vec2(1.0)), 0.0);
        color = scene_color;
        if (scene_weight < 0.9999)
        {
            vec4 fallback_color = u_backgroundParams.y > 0.5
                ? sampleSkybox(lensed_dir) : original;
            color = mix(fallback_color, scene_color, clamp(scene_weight, 0.0, 1.0));
        }
    }

    for (int a = 0; a < MAX_SINGULARITIES; a++)
    {
        if (a >= layer_count)
            break;
        if (layer_alpha[a] > 0.5)
        {
            color.rgb = mix(color.rgb, layer_color[a], layer_alpha[a]);
            color.a = color.a * (1.0 - layer_alpha[a]) + layer_alpha[a];
        }
        else
        {
            // Additive emission must not make a transparent viewport occlude
            // whatever is behind it.
            color.rgb += layer_color[a];
        }
    }

    if (u_counts.y > 0.5)
    {
        // Must explicitly specify LOD 0 for WebGPU
        vec4 overlay = textureLod(u_overlayColor, uv, 0.0);
        float overlay_alpha = clamp(overlay.a, 0.0, 1.0);
        color.rgb = color.rgb * (1.0 - overlay_alpha) + overlay.rgb;
        color.a = color.a * (1.0 - overlay_alpha) + overlay_alpha;
    }

    o_color = color;
}
