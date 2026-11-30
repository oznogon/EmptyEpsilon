[vertex]
#version 450
// Program inputs
layout(set = 1, binding = 0) uniform VertUBO
{
    mat4 u_projection;
    mat4 u_view;
    float u_scale;
    float _pad0;
    float _pad1;
    float _pad2;
};

// Per-vertex inputs
layout(location = 0) in vec3 a_position;

// Per-vertex outputs
layout(location = 0) out vec3 v_texcoords;

void main()
{
    // For texcoords, undo flipping the Z axis and rotation around X axis
    // from code.
    v_texcoords = vec3(a_position.x, a_position.z, -a_position.y);

    // We get rid of the translation component, so the box gets always centered around the camera.
    gl_Position = u_projection * mat4(mat3(u_view)) * vec4(u_scale * a_position, 1.);
}

[fragment]
#version 450
// Program inputs
layout(set = 2, binding = 0) uniform samplerCube u_global_starbox;
layout(set = 2, binding = 1) uniform samplerCube u_local_starbox;
layout(set = 3, binding = 0) uniform FragUBO
{
    float u_starbox_lerp;
    float _pad0;
    float _pad1;
    float _pad2;
};

// Per-fragment inputs.
layout(location = 0) in vec3 v_texcoords;

layout(location = 0) out vec4 o_color;

vec3 fixSeam(vec3 dir)
{
    vec3 ad = abs(dir);
    float ma = max(max(ad.x, ad.y), ad.z);
    float sc = 0.0;
    if (ad.x != ma) sc = max(sc, ad.x);
    if (ad.y != ma) sc = max(sc, ad.y);
    if (ad.z != ma) sc = max(sc, ad.z);
    if (sc > ma * 0.992)
    {
        float bias = ma * 0.006;
        if (ad.x == ma)
            dir.x += sign(dir.x) * bias;
        else if (ad.y == ma)
            dir.y += sign(dir.y) * bias;
        else
            dir.z += sign(dir.z) * bias;
    }
    return dir;
}

void main()
{
    vec3 tc_global = fixSeam(v_texcoords);
    vec3 tc_local = fixSeam(v_texcoords);
    vec4 global_color = texture(u_global_starbox, tc_global);
    vec4 local_color = texture(u_local_starbox, tc_local);

    o_color = mix(global_color, local_color, u_starbox_lerp);
}
