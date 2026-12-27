#pragma once

// 3D GPU draw helpers (Phase 5 of the OpenGL -> SDL3 GPU migration).
// Pipeline cache keyed by (shader, blend, depth-write, cull, topology),
// uniform-block pushes mirroring graphics/gpuUniforms.h, static/dynamic
// buffer helpers, cubemap loading, and viewport helpers.

#include <cstddef>
#include <cstdint>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

struct SDL_GPUDevice;
struct SDL_GPUCommandBuffer;
struct SDL_GPURenderPass;
struct SDL_GPUGraphicsPipeline;
struct SDL_GPUBuffer;
struct SDL_GPUTexture;
struct SDL_GPUSampler;

namespace sp {
namespace gpu {
struct ShaderStages;
}
class Texture;
}

namespace Gpu3D
{
    enum class Blend
    {
        Opaque,   // no blending (opaque 3D)
        Alpha,    // SRC_ALPHA, 1-SRC_ALPHA (nebula, UI-like)
        PremultipliedAlpha, // ONE, 1-SRC_ALPHA (decals, skybox layers)
        Additive, // ONE, ONE (engine glows, transparent pass)
    };
    enum class DepthWrite
    {
        Off,
        On,
    };
    enum class DepthTest
    {
        Off,
        On,
    };
    enum class Cull
    {
        None,
        Back,
    };
    enum class Topology
    {
        Triangles,
        Lines,
        Points,
    };

    // Wrap up SDL3 vertex buffer inputs for shaders.
    // Vertex layouts are shared by 3D draws, locations match .gpu shaders.
    // Split layouts (i.e. particles, fire ring, spacedust) use 2 buffer slots.
    struct VertexInputLayout
    {
        unsigned int attribute_count;
        // Parallel arrays, attribute_count long.
        const unsigned int* locations;
        const unsigned int* buffer_slots;
        const unsigned int* offsets;
        const unsigned int* formats; // SDL_GPUVertexElementFormat values.
        unsigned int buffer_count;
        const unsigned int* buffer_strides; // per buffer slot.
    };

    // Translate VertexInputLayouts into SDL3 GPU’s SDL_GPUVertexInputState,
    // then pass them to the SDL_CreateGPUGraphicsPipeline.
    SDL_GPUGraphicsPipeline* getPipeline(SDL_GPUDevice* device,
        const sp::gpu::ShaderStages* stages, const VertexInputLayout* layout,
        Blend blend, DepthWrite depth_write, DepthTest depth_test, Cull cull,
        Topology topology, float depth_bias = 0.0f);
    void releaseAll(SDL_GPUDevice* device);

    // Ambient pass state mirroring the GL blend/depth-mask choreography in
    // RenderSystem::render3D (opaque: Opaque+On; transparent: Additive+Off;
    // nebula: Alpha+Off; post-opaque: Alpha+Off). Draw sites use the current
    // state unless they set explicit state like their GL counterparts.
    void setPassState(Blend blend, DepthWrite depth_write);
    Blend currentBlend();
    DepthWrite currentDepthWrite();
    // Adjust pipeline blending for rendering transparent overlays into a
    // separate transparent target to be composited by the singularity pass.
    void setOverlayPassEnabled(bool enabled);
    // Use depth-clipping pipeline variants for the current pass. Used by
    // portal views with oblique near planes; other passes keep the default.
    void setDepthClipEnabled(bool enabled);
    bool isDepthClipEnabled();

    // Static buffer upload (own command buffer + wait; safe inside passes).
    SDL_GPUBuffer* createStaticBuffer(SDL_GPUDevice* device, const void* data,
        unsigned int bytes, bool index_buffer);

    // MeshVertex: pos3(0) uv2(1) normal3(2) tangent4(3), stride 48.
    // MeshVertex buffer format shared by ships, planets, shields, decals and
    // shader-based thrusters (object-shader variants consume all four
    // attributes). Shared home for offset/format declaration, otherwise each
    // mesh draw would carry its own copy, and a wrong offset would misbind
    // uv/normal/tangent or cause SDL to reject and not draw the pipeline.
    const VertexInputLayout& meshLayout();
    // MeshVertex subset the explosion shader consumes: pos3(0) normal3(2), stride 48.
    // Subset of meshLayout() with only the attributes explosion.shader reads
    // from the same MeshVertex sphere buffer.
    // On macOS/Metal, declaring unused uv/tangent attributes corrupted the
    // pipeline on creation. As such this probably shouldn't exist, but macOS is
    // a wonderful operating system devoid of bugs and Metal is a very ergonomic
    // interface.
    const VertexInputLayout& explosionLayout();
    // {vec3, vec2} billboard-style quads: pos3(0) uv2(1), stride 20.
    // Interleaved layout for per-draw generated quads like beams and decals.
    // Declaration matches those shaders' inputs and the dynamic-upload buffer
    // buffer layout. Without it each draw would need its own vertex
    // declaration.
    const VertexInputLayout& quadLayout();
    // Split position/uv (fire ring, explosion particles): vec3 @ binding 0,
    // vec2 @ binding 1.
    // Split position/UV buffers for quads, used for fire ring and explosion
    // particles. Rewrite positions each frame, upload uv/index once in split
    // streams to avoid re-uploading or binding the wrong buffer to a slot.
    const VertexInputLayout& splitQuadLayout();
    // Fullscreen post triangle: pos2(0) uv2(1), stride 16.
    // Fullscreen post triangle, matching the warp/glitch shaders' vec2 inputs.
    // Since it's one large triangle overlap and not a quad, using quadLayout()
    // would read a vec3 position and a UV offset 4 bytes off from every 16-byte
    // vertex.
    const VertexInputLayout& postLayout();
    // Starbox cube: pos3(0), stride 12.
    // Position-only layout for the starbox cube.
    const VertexInputLayout& positionLayout();
    // Particles: ParticleData @ binding 0, uv2 @ binding 1.
    // Two-stream layout of particleEffect's buffers, interleaved
    // {pos3, color3, size, face_camera} on binding 0, static quad uv on binding 1.
    // particles.shader declares center@0, texcoords@1, color@2, size@3,
    // face_camera@4, and this layout is the only mapping of buffer offsets onto
    // those locations.
    const VertexInputLayout& particlesLayout();
    // Spacedust: vec3 @ binding 0, float @ binding 1.
    // Two-stream layout. spacedust.shader orients each spacedust line streak
    // from the 2nd stream's sign float, so bind to the correct attribute to
    // orient streaks in the correct direction.
    const VertexInputLayout& spacedustLayout();
    // Nebula batch: center vec3(0), rotated corner vec2(1), uv vec2(2),
    // params vec4(3) = {size, color_val, alpha, light}, stride 44.
    // Describe NebulaBatchVertex for billboardBatch.shader, which expands
    // corners in the vertex shader so all clouds draw in one call. Without it,
    // nebula rendering reverts to one billboard draw per cloud and performance
    // tanks.
    const VertexInputLayout& nebulaLayout();

    // Spacedust/particles are uploaded via custom two-block layouts inline.

    // Uniform pushes (vertex slot 0 / fragment slot 0). View/projection come
    // from ShaderRegistry's active matrices.
    void pushVertexModel(SDL_GPUCommandBuffer* commands, const glm::mat4& model);
    void pushBillboard(SDL_GPUCommandBuffer* commands, const glm::mat4& model,
        const glm::vec4& color, float light_intensity, const glm::vec2& proximity_fade,
        float rotation = 0.0f, bool face_camera = false);
    void pushNebulaBatch(SDL_GPUCommandBuffer* commands, const glm::vec2& proximity_fade);
    void pushBasic(SDL_GPUCommandBuffer* commands, const glm::vec4& color);
    void pushObject(SDL_GPUCommandBuffer* commands, const glm::vec3& ambient_dir,
        const glm::vec3& specular_dir, float time, const glm::vec4& illumination_modulation);
    void pushPlanet(SDL_GPUCommandBuffer* commands, const glm::vec3& specular_dir,
        const glm::vec4& color, const glm::vec4& atmosphere, float time);
    void pushPlanetRing(SDL_GPUCommandBuffer* commands, const glm::vec4& color,
        float inner_radius_fraction, float band_frequency, float band_contrast,
        float gaps, float opacity);
    void pushShield(SDL_GPUCommandBuffer* commands, const glm::vec4& color,
        const glm::vec3& camera_position, float shell_offset, const glm::mat4& model);
    void pushExplosion(SDL_GPUCommandBuffer* commands, const glm::mat4& model,
        float time, const glm::vec4& color);
    void pushStarbox(SDL_GPUCommandBuffer* commands, const glm::mat4& projection,
        const glm::mat4& view, float scale, float lerp);
    void pushSpacedust(SDL_GPUCommandBuffer* commands, const glm::mat4& projection,
        const glm::mat4& rotation, const glm::mat4& rotation_previous,
        const glm::vec3& camera_position, const glm::vec3& box_size,
        const glm::vec3& camera_delta, const glm::vec2& pixel_size,
        float min_streak, float max_streak,
        const glm::vec2& near_fade, const glm::vec2& far_fade);
    void pushParticles(SDL_GPUCommandBuffer* commands, const glm::mat4& projection,
        const glm::mat4& view);
    void pushWarp(SDL_GPUCommandBuffer* commands, float amount);
    void pushGlitch(SDL_GPUCommandBuffer* commands, float magtitude, float delta);

    // Lighting helpers (ambient/specular light direction math).
    glm::vec3 ambientDirection(const glm::vec3& target_worldspace);
    glm::vec3 specularDirection(const glm::vec3& target_worldspace);

    void bindOneSampler(SDL_GPURenderPass* pass, SDL_GPUTexture* texture, SDL_GPUSampler* sampler);
    void bindSamplers(SDL_GPURenderPass* pass, SDL_GPUTexture* const* textures,
        SDL_GPUSampler* sampler, unsigned int count);
    // Resolve a TextureManager/BasicTexture to its GPU texture + matching
    // sampler (smooth/repeat/mipmap/anisotropy state mirrored from the texture).
    // use_mipmaps=false forces base-level minification for debug views.
    bool resolveTexture(struct SDL_GPUDevice* device, class sp::Texture* texture,
        SDL_GPUTexture*& out_texture, SDL_GPUSampler*& out_sampler,
        bool use_mipmaps = true);
    // ShaderRegistry::Shaders id -> GpuShaderRegistry name ("objectShader:...").
    const char* shaderName(int shader_id);
    void bindBuffersAndDraw(SDL_GPURenderPass* pass,
        SDL_GPUBuffer* const* vertex_buffers, unsigned int vertex_buffer_count,
        SDL_GPUBuffer* index_buffer, unsigned int index_count, unsigned int vertex_count);
    void setViewportFromPixels(int x, int y, int w, int h);

    // Interleaved {vec3,vec2} quad draw (nebula, billboards, reticule):
    // pipeline + shared dynamic upload + draw. Caller pushes uniforms; the
    // texture/sampler are bound after the upload because the dynamic upload
    // suspends and resumes the render pass.
    void drawQuad(SDL_GPUDevice* device, const sp::gpu::ShaderStages* stages,
        const void* quad_verts, SDL_GPUTexture* texture, SDL_GPUSampler* sampler,
        Blend blend, DepthWrite depth_write);
    void drawBillboard(SDL_GPUDevice* device, const sp::gpu::ShaderStages* stages,
        SDL_GPUTexture* texture, SDL_GPUSampler* sampler, const glm::vec3& center,
        const glm::vec4& color, float light_intensity, const glm::vec2& proximity_fade,
        float rotation, Blend blend, DepthWrite depth_write, bool face_camera = false);
    // Batched billboard geometry (nebula clouds): caller-owned interleaved
    // vertex/index buffers, grown as needed and uploaded per flush.
    struct NebulaBatchVertex
    {
        glm::vec3 center{0.0f};
        glm::vec2 corner{0.0f}; // rotated, in [-0.5, 0.5]
        glm::vec2 uv{0.0f};
        float params[4]{1.0f, 1.0f, 1.0f, 0.0f}; // size, color_val, alpha, light
        glm::vec2 proximity_fade{0.0f}; // per-nebula near fade range
    };
    static_assert(sizeof(NebulaBatchVertex) == 52, "NebulaBatchVertex packing");
    struct NebulaBatchBuffer
    {
        SDL_GPUBuffer* vertex_buffer = nullptr;
        SDL_GPUBuffer* index_buffer = nullptr;
        unsigned int vertex_bytes = 0;
        unsigned int index_bytes = 0;
    };
    // Uploads verts/indices (growing the buffers if needed) and draws them
    // with the billboardBatch shader. The dynamic upload suspends/resumes
    // the render pass, so pipeline/sampler are bound after uploading.
    void drawNebulaBatch(SDL_GPUDevice* device, const sp::gpu::ShaderStages* stages,
        NebulaBatchBuffer& buffers, const NebulaBatchVertex* verts, unsigned int vertex_count,
        const uint16_t* indices, unsigned int index_count,
        SDL_GPUTexture* texture, SDL_GPUSampler* sampler,
        const glm::vec2& proximity_fade, Blend blend, DepthWrite depth_write);
    void drawPostQuad(SDL_GPUDevice* device, const sp::gpu::ShaderStages* stages,
        SDL_GPUTexture* texture, SDL_GPUSampler* sampler, bool glitch,
        float value0, float value1);
    // Fullscreen quad with an arbitrary sampler set and fragment uniform block.
    void drawPostQuadCustom(SDL_GPUDevice* device, const sp::gpu::ShaderStages* stages,
        SDL_GPUTexture* const* textures, SDL_GPUSampler* const* samplers,
        unsigned int texture_count, const void* fragment_uniforms,
        unsigned int fragment_uniform_size, Blend blend, DepthWrite depth_write);

    // Split-buffer dynamic geometry (particles, fire ring, spacedust):
    // caller-owned buffers, grown as needed, uploaded per draw.
    struct DynamicSplitDraw
    {
        SDL_GPUBuffer* positions = nullptr;
        SDL_GPUBuffer* uvs = nullptr;
        SDL_GPUBuffer* indices = nullptr;
        unsigned int position_bytes = 0;
        unsigned int uv_bytes = 0;
        unsigned int index_bytes = 0;
    };
    bool ensureSplitBuffers(SDL_GPUDevice* device, DynamicSplitDraw& buffers,
        unsigned int position_bytes, unsigned int uv_bytes, unsigned int index_bytes);
    bool uploadSplitBuffers(SDL_GPUDevice* device, DynamicSplitDraw& buffers,
        const void* positions, unsigned int position_bytes,
        const void* uvs, unsigned int uv_bytes,
        const void* indices, unsigned int index_bytes);
    void drawSplitBuffers(SDL_GPURenderPass* pass, const sp::gpu::ShaderStages* stages,
        const VertexInputLayout* layout, const DynamicSplitDraw& buffers,
        unsigned int index_count, unsigned int vertex_count,
        Blend blend, DepthWrite depth_write, Topology topology = Topology::Triangles);

    // Cube-map texture (skybox files "<dir>/{right,left,top,bottom,front,back}.png").
    class GpuCubemap
    {
    public:
        GpuCubemap() = default;
        explicit GpuCubemap(const char* directory);
        ~GpuCubemap();

        GpuCubemap(const GpuCubemap&) = delete;
        GpuCubemap& operator=(const GpuCubemap&) = delete;

        SDL_GPUTexture* get() const { return texture; }

    private:
        SDL_GPUDevice* device = nullptr;
        SDL_GPUTexture* texture = nullptr;
    };
}
