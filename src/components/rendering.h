#pragma once
#include <memory>
#include <random>

#include "io/dataBuffer.h"
#include "graphics/texture.h"
#include "mesh.h"
#include "shaderRegistry.h"
#include "nebulaVolumeRenderer.h"

struct SDL_GPUBuffer;

struct MeshRef
{
    string name;
    Mesh* ptr = nullptr;
};
struct TextureRef
{
    string name;
    sp::Texture* ptr = nullptr;
};

class MeshRenderComponent
{
public:
    MeshRef mesh;
    TextureRef texture;
    TextureRef specular_texture;
    TextureRef illumination_texture;
    TextureRef normal_texture;
    glm::vec3 mesh_offset{};
    float scale = 1.0f;
    glm::vec4 illumination_modulation{1.0f, 1.0f, 1.0f, 1.0f};

    Mesh* getMesh();
    sp::Texture* getTexture();
    sp::Texture* getSpecularTexture();
    sp::Texture* getIlluminationTexture();
    sp::Texture* getNormalTexture();
};

// Client-side visual state; intentionally not replicated.
class MeshRenderAnimation
{
public:
    float bank_angle = 0.0f;
};

class EngineEmitter
{
public:
    float last_engine_particle_time = 0.0f;

    struct Emitter {
        glm::vec3 position{};
        glm::vec3 color{};
        float scale;
    };
    std::vector<Emitter> emitters;
    bool emitters_dirty = true;
};

class BillboardRenderer
{
public:
    string texture;
    float size = 512.0f;
    // Face the camera position when true, or align with the camera forward vector when false.
    bool face_camera = true;
};

// Render as a singularity shader pass. An entity that uses this should
// typically have a BillboardRenderer component as a fallback.
class SingularityRenderer
{
public:
    enum class Type
    {
        BlackHole,
        WormHole
    };

    Type type = Type::BlackHole;
    // Full effect radius in world units. For black holes this is the extent
    // of the accretion disk from the center; defaults to 5U (5000 units).
    float radius = 5000.0f;
    // Accretion disk inner/outer radii relative to the scaled singularity core.
    float ring_inner_scale = 1.45f;
    float ring_outer_scale = 5.0f;
    // Scales gravitational ray bending for both background lensing and the
    // black hole ray trace.
    float lensing_strength = 1.0f;
    // Disk/portal color brightness and photon-sphere glow multiplier.
    float brightness = 1.0f;
    float glow_strength = 1.0f;
    // Animation rate for the accretion disk streaks and wormhole swirl.
    float spin_speed = 1.0f;
};

class Zone;

class NebulaRenderer
{
public:
    struct Cloud
    {
        glm::vec2 offset{0, 0};
        // Height above the gameplay plane for 3D volumetric cloud placement.
        float offset_z = 0.0f;
        TextureRef texture;
        float size = 512.0f;
        // Billboard rotation in degrees. Negative values fall back to a
        // deterministic angle derived from the offset.
        float rotation = -1.0f;
    };

    // Distance from the nebula edge (radius) beyond which clouds are not
    // drawn at all in perspective views. The 100000 default keeps distant
    // nebulae visible well past the default 25000-unit draw distance; the
    // fade-out band at the limit prevents popping.
    float render_range = 100000.0f;
    float radius = 5000.0f;
    float fog_transition_distance = 1000.0f;
    glm::vec3 fog_color{0.02f, 0.01f, 0.03f};
    // Multiplier on the number of seed-generated clouds distributed through the volume.
    // 0.0 = no clouds, 1.0 = baseline (500 clouds), >1.0 = more clouds. For explicit cloud
    // lists (seed = 0), scales cloud/fog volume alpha instead.
    float cloud_density = 1.0f;
    // In-nebula visibility distance: the fog draw distance used when the camera is fully inside
    // the nebula. Lower values make objects fade out sooner while inside the cloud.
    float visibility_distance = 1000.0f;
    // Randomization seed for deterministic cloud generation.
    // When non-zero, clouds are generated locally from this seed whenever the seed,
    // cloud density, or Zone outline changes. Changing them in GM Tweaks immediately
    // regenerates the clouds. When seed is 0, no seed-based generation occurs; clouds
    // must be set explicitly.
    uint32_t seed = 0;
    uint32_t last_generated_seed = 0;
    uint32_t last_generated_cloud_count = 0;
    // Local cache of the Zone outline and volume settings used for the last seed generation.
    std::vector<glm::vec2> last_generated_zone_outline;
    bool last_generated_with_zone = false;
    bool last_generated_volumetric = false;
    float last_generated_volumetric_height = 0.0f;
    std::vector<Cloud> clouds;
    bool clouds_dirty = false;

    // Enables 3D cloud placement instead of a flat cloud plane.
    bool volumetric = false;
    // Vertical half-extent of the 3D cloud volume. Values <= 0 derive it from radius.
    float volumetric_height = 0.0f;

    // If zone has a valid outline, generated clouds are distributed inside it
    // instead of within radius.
    void generateCloudsFromSeed(const Zone* zone = nullptr);
};

class ExplosionEffect
{
public:
    constexpr static float max_lifetime = 2.0f;
    constexpr static int particle_count = 1000;

    float lifetime = max_lifetime;
    float size = 1.0;
    glm::vec3 particle_directions[particle_count];
    bool radar = false;
    bool electrical = false;

    // Fit elements in a uint8 - at 4 vertices per quad, that's (256 / 4 =) 64 quads.
    static constexpr size_t max_quad_count = particle_count * 4;
    // GPU mirrors (split position/uv/index buffers, sized for max_quad_count).
    SDL_GPUBuffer* gpu_vertex_buffer = nullptr;
    SDL_GPUBuffer* gpu_uv_buffer = nullptr;
    SDL_GPUBuffer* gpu_index_buffer = nullptr;
};


class PlanetRender
{
public:
    float size;
    float cloud_size;
    float atmosphere_size;
    string texture;
    string cloud_texture;
    string atmosphere_texture;
    glm::vec3 atmosphere_color{};
    float distance_from_movement_plane;
};
