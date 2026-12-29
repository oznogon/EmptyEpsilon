#include "gpuRender3D.h"

#include <array>
#include <cstring>
#include <map>
#include <tuple>
#include <vector>

#include "logging.h"
#include "shaderRegistry.h"
#include "resources.h"
#include <graphics/image.h>
#include <stringImproved.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <graphics/gpuContext.h>
#include <graphics/gpuShader.h>
#include <graphics/gpuTexture.h>
#include <graphics/gpuUniforms.h>
#include <graphics/renderTarget.h>
#include <graphics/texture.h>

namespace Gpu3D
{
    namespace
    {
        // Most 3D draws repeat the same pipeline state (nebula billboards,
        // particles, etc.) so cache to avoid a tuple map lookup for every
        // consecutive draw.
        using PipelineKey = std::tuple<
            const sp::gpu::ShaderStages* /* sp::gpu::ShaderStages* stages */,
            const VertexInputLayout* /* VertexInputLayout* layout */,
            int /* blend */,
            int /* depth_write */,
            int /* depth_test */,
            int /* cull */,
            int /* topology */,
            unsigned int /* int color_format */,
            unsigned int /* int depth_format */,
            unsigned int /* int sample_count */,
            int /* bias_key */,
            bool /* overlay_pass */,
            bool /* depth_clip */
        >;
        std::map<PipelineKey, SDL_GPUGraphicsPipeline*> pipeline_cache;

        struct LastPipelineCache
        {
            const sp::gpu::ShaderStages* stages = nullptr;
            const VertexInputLayout* layout = nullptr;
            int blend = -1;
            int depth_write = -1;
            int depth_test = -1;
            int cull = -1;
            int topology = -1;
            unsigned int color_format = 0;
            unsigned int depth_format = 0;
            unsigned int sample_count = 0;
            int bias_key = -1;
            bool overlay_pass = false;
            bool depth_clip = false;
            SDL_GPUGraphicsPipeline* pipeline = nullptr;
        };
        LastPipelineCache last_pipeline;

        Blend pass_blend = Blend::Opaque;
        DepthWrite pass_depth_write = DepthWrite::On;
        bool overlay_pass_mode = false;
        bool depth_clip_enabled = false;
    }

    void setPassState(Blend blend, DepthWrite depth_write)
    {
        pass_blend = blend;
        pass_depth_write = depth_write;
    }

    void setOverlayPassEnabled(bool enabled)
    {
        overlay_pass_mode = enabled;
    }

    void setDepthClipEnabled(bool enabled)
    {
        depth_clip_enabled = enabled;
    }

    bool isDepthClipEnabled()
    {
        return depth_clip_enabled;
    }

    Blend currentBlend()
    {
        return pass_blend;
    }

    DepthWrite currentDepthWrite()
    {
        return pass_depth_write;
    }

    SDL_GPUGraphicsPipeline* getPipeline(SDL_GPUDevice* device,
        const sp::gpu::ShaderStages* stages, const VertexInputLayout* layout,
        Blend blend, DepthWrite depth_write, DepthTest depth_test, Cull cull,
        Topology topology, float depth_bias)
    {
        if (!device || !stages || !stages->vertex || !stages->fragment || !layout)
            return nullptr;

        unsigned int color_format = sp::RenderTarget::getGpuTargetFormat();
        unsigned int depth_format = sp::RenderTarget::getGpuDepthFormat();
        if (!color_format) return nullptr;

        int bias_key = depth_bias == 0.0f ? 0 : 1;
        const unsigned int sample_count = sp::RenderTarget::getGpuSampleCount();
        const bool depth_clip = sp::gpu::depthClampDisabled() || depth_clip_enabled;

        if (last_pipeline.pipeline
            && last_pipeline.stages == stages
            && last_pipeline.layout == layout
            && last_pipeline.blend == static_cast<int>(blend)
            && last_pipeline.depth_write == static_cast<int>(depth_write)
            && last_pipeline.depth_test == static_cast<int>(depth_test)
            && last_pipeline.cull == static_cast<int>(cull)
            && last_pipeline.topology == static_cast<int>(topology)
            && last_pipeline.color_format == color_format
            && last_pipeline.depth_format == depth_format
            && last_pipeline.sample_count == sample_count
            && last_pipeline.bias_key == bias_key
            && last_pipeline.overlay_pass == overlay_pass_mode
            && last_pipeline.depth_clip == depth_clip
        ) return last_pipeline.pipeline;

        PipelineKey key{stages, layout, static_cast<int>(blend), static_cast<int>(depth_write),
            static_cast<int>(depth_test), static_cast<int>(cull), static_cast<int>(topology),
            color_format, depth_format, sample_count, bias_key, overlay_pass_mode, depth_clip};

        auto it = pipeline_cache.find(key);
        if (it != pipeline_cache.end()) return it->second;

        SDL_GPUVertexBufferDescription buffer_descs[2];
        for (unsigned int b = 0; b < layout->buffer_count && b < 2; b++)
        {
            buffer_descs[b].slot = b;
            buffer_descs[b].pitch = layout->buffer_strides[b];
            buffer_descs[b].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
            buffer_descs[b].instance_step_rate = 0;
        }

        SDL_GPUVertexAttribute attributes[5];
        for (unsigned int n = 0; n < layout->attribute_count && n < 5; n++)
        {
            attributes[n].location = layout->locations[n];
            attributes[n].buffer_slot = layout->buffer_slots[n];
            attributes[n].format = static_cast<SDL_GPUVertexElementFormat>(layout->formats[n]);
            attributes[n].offset = layout->offsets[n];
        }

        // Define blend states as SDL GPU blendfactors
        SDL_GPUColorTargetBlendState blend_state{};
        blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        switch (blend)
        {
        case Blend::Alpha:
            blend_state.enable_blend = true;
            blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
            blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            break;
        case Blend::PremultipliedAlpha:
            blend_state.enable_blend = true;
            blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            break;
        case Blend::Additive:
            blend_state.enable_blend = true;
            blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            break;
        case Blend::Opaque:
        default:
            blend_state.enable_blend = false;
            break;
        }

        // Additive overlays are composited by adding their color, so keep the
        // alpha channel clear, otherwise the shader alpha-blends the background
        // away.
        if (overlay_pass_mode && blend == Blend::Additive)
        {
            blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        }

        SDL_GPUColorTargetDescription color_target{};
        color_target.format = static_cast<SDL_GPUTextureFormat>(color_format);
        color_target.blend_state = blend_state;

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = stages->vertex;
        info.fragment_shader = stages->fragment;
        info.vertex_input_state.num_vertex_buffers = layout->buffer_count;
        info.vertex_input_state.vertex_buffer_descriptions = buffer_descs;
        info.vertex_input_state.num_vertex_attributes = layout->attribute_count;
        info.vertex_input_state.vertex_attributes = attributes;

        // Define shape types as SDL GPU primitivetypes
        switch (topology)
        {
        case Topology::Lines:
            info.primitive_type = SDL_GPU_PRIMITIVETYPE_LINELIST;
            break;
        case Topology::Points:
            info.primitive_type = SDL_GPU_PRIMITIVETYPE_POINTLIST;
            break;
        case Topology::Triangles:
        default:
            info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            break;
        }

        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode =
            cull == Cull::Back ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
        info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        // Depth clipping is required on Android (depthClamp device feature
        // disabled) and for portal views with oblique near planes.
        info.rasterizer_state.enable_depth_clip = depth_clip;

        if (bias_key)
        {
            info.rasterizer_state.enable_depth_bias = true;
            info.rasterizer_state.depth_bias_constant_factor = depth_bias;
            info.rasterizer_state.depth_bias_slope_factor = depth_bias;
        }

        info.multisample_state.sample_count = static_cast<SDL_GPUSampleCount>(sp::RenderTarget::getGpuSampleCount());
        info.depth_stencil_state.enable_depth_test = depth_test == DepthTest::On;
        info.depth_stencil_state.compare_op = sp::gpu::isReversedDepthFormat(depth_format)
            ? SDL_GPU_COMPAREOP_GREATER
            : SDL_GPU_COMPAREOP_LESS;
        info.depth_stencil_state.enable_depth_write = depth_test == DepthTest::On && depth_write == DepthWrite::On;
        info.target_info.num_color_targets = 1;
        info.target_info.color_target_descriptions = &color_target;

        if (depth_format)
        {
            info.target_info.has_depth_stencil_target = true;
            info.target_info.depth_stencil_format = static_cast<SDL_GPUTextureFormat>(depth_format);
        }

        SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
        if (!pipeline)
        {
            LOG(Error, "[gpu-3d] Pipeline creation failed: ", SDL_GetError());
            return nullptr;
        }

        pipeline_cache[key] = pipeline;
        last_pipeline = {
            stages, layout, static_cast<int>(blend),
            static_cast<int>(depth_write), static_cast<int>(depth_test),
            static_cast<int>(cull), static_cast<int>(topology), color_format,
            depth_format, sample_count, bias_key, overlay_pass_mode, depth_clip,
            pipeline
        };

        return pipeline;
    }

    void releaseAll(SDL_GPUDevice* device)
    {
        if (!device) return;

        for (auto& [key, pipeline] : pipeline_cache)
            SDL_ReleaseGPUGraphicsPipeline(device, pipeline);

        pipeline_cache.clear();
        last_pipeline.pipeline = nullptr;
    }

    SDL_GPUBuffer* createStaticBuffer(SDL_GPUDevice* device, const void* data,
        unsigned int bytes, bool index_buffer)
    {
        if (!device || !data || !bytes) return nullptr;

        SDL_GPUBufferCreateInfo info{};
        info.usage = index_buffer ? SDL_GPU_BUFFERUSAGE_INDEX : SDL_GPU_BUFFERUSAGE_VERTEX;
        info.size = bytes;

        SDL_GPUBuffer* buffer = SDL_CreateGPUBuffer(device, &info);
        if (!buffer)
        {
            LOG(Error, "[gpu-3d] Static buffer creation failed: ", SDL_GetError());
            return nullptr;
        }

        SDL_GPUTransferBufferCreateInfo transfer_info{};
        transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        transfer_info.size = bytes;

        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &transfer_info);
        if (!transfer)
        {
            SDL_ReleaseGPUBuffer(device, buffer);
            return nullptr;
        }

        void* mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
        if (!mapped)
        {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            SDL_ReleaseGPUBuffer(device, buffer);
            return nullptr;
        }

        std::memcpy(mapped, data, bytes);
        SDL_UnmapGPUTransferBuffer(device, transfer);
        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
        if (!commands)
        {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            SDL_ReleaseGPUBuffer(device, buffer);
            return nullptr;
        }

        SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
        SDL_GPUTransferBufferLocation source{};
        source.transfer_buffer = transfer;
        SDL_GPUBufferRegion dest{};
        dest.buffer = buffer;
        dest.size = bytes;
        SDL_UploadToGPUBuffer(pass, &source, &dest, false);
        SDL_EndGPUCopyPass(pass);

        // Mesh buffers are immutable and uploaded before their draw. Submit
        // asynchronously so loading new meshes doesn't block the render loop.
        bool ok = SDL_SubmitGPUCommandBuffer(commands);
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        if (!ok)
        {
            SDL_ReleaseGPUBuffer(device, buffer);
            return nullptr;
        }

        return buffer;
    }

    // MeshVertex buffer format shared by ships, planets, shields, decals and
    // shader-based thrusters. Source of truth for offset/format declaration,
    // otherwise each mesh draw would carry its own copy, potentially misbind
    // uv/normal/tangent, or cause SDL to reject and not draw the pipeline.
    const VertexInputLayout& meshLayout()
    {
        static const unsigned int locations[] = {0, 1, 2, 3};
        static const unsigned int slots[] = {0, 0, 0, 0};
        static const unsigned int offsets[] = {0, 24, 12, 32};
        static const unsigned int formats[] = {
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,
        };
        static const unsigned int strides[] = {48};
        static const VertexInputLayout layout{4, locations, slots, offsets, formats, 1, strides};
        return layout;
    }

    // Explosion shader layout.
    const VertexInputLayout& explosionLayout()
    {
        static const unsigned int locations[] = {0, 2};
        static const unsigned int slots[] = {0, 0};
        static const unsigned int offsets[] = {0, 12};
        static const unsigned int formats[] = {
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
        };
        static const unsigned int strides[] = {48};
        static const VertexInputLayout layout{2, locations, slots, offsets, formats, 1, strides};
        return layout;
    }

    const VertexInputLayout& quadLayout()
    {
        static const unsigned int locations[] = {0, 1};
        static const unsigned int slots[] = {0, 0};
        static const unsigned int offsets[] = {0, 12};
        static const unsigned int formats[] = {
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
        };
        static const unsigned int strides[] = {20};
        static const VertexInputLayout layout{2, locations, slots, offsets, formats, 1, strides};
        return layout;
    }

    // Split position/UV buffers for quads, used for fire ring and explosion
    // particles. Rewrite positions each frame, upload uv/index once in split
    // streams to avoid re-uploading or binding the wrong buffer to a slot.
    const VertexInputLayout& splitQuadLayout()
    {
        static const unsigned int locations[] = {0, 1};
        static const unsigned int slots[] = {0, 1};
        static const unsigned int offsets[] = {0, 0};
        static const unsigned int formats[] = {
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
        };
        static const unsigned int strides[] = {12, 8};
        static const VertexInputLayout layout{2, locations, slots, offsets, formats, 2, strides};
        return layout;
    }

    // Fullscreen post triangle, matching the warp/glitch shaders' vec2 inputs.
    // Since it's one large triangle overlap and not a quad, using quadLayout()
    // would read a vec3 position and a UV offset 4 bytes off from every 16-byte
    // vertex.
    const VertexInputLayout& postLayout()
    {
        static const unsigned int locations[] = {0, 1};
        static const unsigned int slots[] = {0, 0};
        static const unsigned int offsets[] = {0, 8};
        static const unsigned int formats[] = {
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
        };
        static const unsigned int strides[] = {16};
        static const VertexInputLayout layout{2, locations, slots, offsets, formats, 1, strides};
        return layout;
    }

    // Position-only layout for the starbox cube.
    const VertexInputLayout& positionLayout()
    {
        static const unsigned int locations[] = {0};
        static const unsigned int slots[] = {0};
        static const unsigned int offsets[] = {0};
        static const unsigned int formats[] = {SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3};
        static const unsigned int strides[] = {12};
        static const VertexInputLayout layout{1, locations, slots, offsets, formats, 1, strides};
        return layout;
    }

    // Generic particle layouts.
    const VertexInputLayout& particlesLayout()
    {
        static const unsigned int locations[] = {0, 2, 3, 4, 1};
        static const unsigned int slots[] = {0, 0, 0, 0, 1};
        static const unsigned int offsets[] = {0, 12, 24, 28, 0};
        static const unsigned int formats[] = {
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
        };
        static const unsigned int strides[] = {32, 8};
        static const VertexInputLayout layout{5, locations, slots, offsets, formats, 2, strides};
        return layout;
    }

    // Spacedust shader layouts.
    const VertexInputLayout& spacedustLayout()
    {
        static const unsigned int locations[] = {0, 1};
        static const unsigned int slots[] = {0, 1};
        static const unsigned int offsets[] = {0, 0};
        static const unsigned int formats[] = {
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT,
        };
        static const unsigned int strides[] = {12, 4};
        static const VertexInputLayout layout{2, locations, slots, offsets, formats, 2, strides};
        return layout;
    }

    // Nebula cloud layouts.
    const VertexInputLayout& nebulaLayout()
    {
        static const unsigned int locations[] = {0, 1, 2, 3, 4};
        static const unsigned int slots[] = {0, 0, 0, 0, 0};
        static const unsigned int offsets[] = {0, 12, 20, 28, 44};
        static const unsigned int formats[] = {
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
        };
        static const unsigned int strides[] = {52};
        static const VertexInputLayout layout{5, locations, slots, offsets, formats, 1, strides};
        return layout;
    }

    void pushVertexModel(SDL_GPUCommandBuffer* commands, const glm::mat4& model)
    {
        sp::gpu::VertexUniforms uniforms;
        uniforms.model = model;
        uniforms.view = ShaderRegistry::getActiveView();
        uniforms.projection = ShaderRegistry::getActiveProjection();
        SDL_PushGPUVertexUniformData(commands, 0, &uniforms, sizeof(uniforms));
    }

    void pushBillboard(SDL_GPUCommandBuffer* commands, const glm::mat4& model,
        const glm::vec4& color, float light_intensity, const glm::vec2& proximity_fade,
        float rotation, bool face_camera)
    {
        sp::gpu::BillboardVertexUniforms vert{};
        vert.base.model = model;
        vert.base.view = ShaderRegistry::getActiveView();
        vert.base.projection = ShaderRegistry::getActiveProjection();
        vert.color = color;
        vert.rotation = rotation;
        // The first padding slot is consumed as u_face_camera by billboard.shader.
        vert._pad0 = face_camera ? 1.0f : 0.0f;
        SDL_PushGPUVertexUniformData(commands, 0, &vert, sizeof(vert));
        sp::gpu::BillboardFragmentUniforms frag{};
        frag.color = color;
        frag.fogColor = glm::vec4(ShaderRegistry::getFogColor(), ShaderRegistry::getFogStrength());
        frag.fogDistance = ShaderRegistry::getFogDistance();
        frag.lightIntensity = light_intensity;
        frag.proximityFade = glm::vec4(proximity_fade.x, proximity_fade.y, 0.0f, 0.0f);
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
    }

    void pushNebulaBatch(SDL_GPUCommandBuffer* commands, const glm::vec2& proximity_fade)
    {
        sp::gpu::BillboardBatchVertexUniforms vert{};
        vert.view = ShaderRegistry::getActiveView();
        vert.projection = ShaderRegistry::getActiveProjection();
        vert.fogDistance = ShaderRegistry::getFogDistance();
        vert.fogStrength = ShaderRegistry::getFogStrength();
        vert.proximityFade = glm::vec4(proximity_fade.x, proximity_fade.y, 0.0f, 0.0f);
        SDL_PushGPUVertexUniformData(commands, 0, &vert, sizeof(vert));
    }

    void pushBasic(SDL_GPUCommandBuffer* commands, const glm::vec4& color)
    {
        // Vertex block intentionally not pushed: basic-vertex users push their
        // own model block (pushVertexModel) to match draw order.
        sp::gpu::BasicFragmentUniforms frag{};
        frag.color = color;
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
    }

    void pushObject(SDL_GPUCommandBuffer* commands, const glm::vec3& ambient_dir,
        const glm::vec3& specular_dir, float time, const glm::vec4& illumination_modulation)
    {
        sp::gpu::ObjectFragmentUniforms frag{};
        frag.ambientLightDirection = glm::vec4(ambient_dir, 0.0f);
        frag.specularLightDirection = glm::vec4(specular_dir, 0.0f);
        frag.fogColor = glm::vec4(ShaderRegistry::getFogColor(), ShaderRegistry::getFogStrength());
        frag.fogDistance = ShaderRegistry::getFogDistance();
        frag.time = time;
        frag.illuminationModulation = illumination_modulation;
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
    }

    void pushPlanet(SDL_GPUCommandBuffer* commands, const glm::vec3& specular_dir,
        const glm::vec4& color, const glm::vec4& atmosphere, float time)
    {
        sp::gpu::PlanetFragmentUniforms frag{};
        frag.specularLightDirection = glm::vec4(specular_dir, 0.0f);
        frag.color = color;
        frag.atmosphereColor = atmosphere;
        frag.fogColor = glm::vec4(ShaderRegistry::getFogColor(), ShaderRegistry::getFogStrength());
        frag.fogDistance = ShaderRegistry::getFogDistance();
        frag.time = time;
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
    }

    void pushPlanetRing(SDL_GPUCommandBuffer* commands, const glm::vec4& color,
        float inner_radius_fraction, float band_frequency, float band_contrast,
        float gaps, float opacity)
    {
        sp::gpu::PlanetRingFragmentUniforms frag{};
        frag.color = color;
        frag.fogColor = glm::vec4(ShaderRegistry::getFogColor(), ShaderRegistry::getFogStrength());
        frag.fogDistance = ShaderRegistry::getFogDistance();
        frag.innerRadius = inner_radius_fraction;
        frag.bandFrequency = band_frequency;
        frag.bandContrast = band_contrast;
        frag.gaps = gaps;
        frag.opacity = opacity;
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
    }

    void pushShield(SDL_GPUCommandBuffer* commands, const glm::vec4& color,
        const glm::vec3& camera_position, float shell_offset, const glm::mat4& model)
    {
        sp::gpu::ShieldVertexUniforms vert{};
        vert.base.model = model;
        vert.base.view = ShaderRegistry::getActiveView();
        vert.base.projection = ShaderRegistry::getActiveProjection();
        vert.shellOffset = shell_offset;
        SDL_PushGPUVertexUniformData(commands, 0, &vert, sizeof(vert));
        sp::gpu::ShieldFragmentUniforms frag{};
        frag.color = color;
        frag.cameraPosition = glm::vec4(camera_position, 0.0f);
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
    }

    void pushExplosion(SDL_GPUCommandBuffer* commands, const glm::mat4& model,
        float time, const glm::vec4& color)
    {
        sp::gpu::ExplosionVertexUniforms vert{};
        vert.base.model = model;
        vert.base.view = ShaderRegistry::getActiveView();
        vert.base.projection = ShaderRegistry::getActiveProjection();
        vert.time = time;
        SDL_PushGPUVertexUniformData(commands, 0, &vert, sizeof(vert));
        sp::gpu::BasicFragmentUniforms frag{};
        frag.color = color;
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
    }

    void pushStarbox(SDL_GPUCommandBuffer* commands, const glm::mat4& projection,
        const glm::mat4& view, float scale, float lerp)
    {
        sp::gpu::StarboxVertexUniforms vert{};
        vert.projection = projection;
        vert.view = view;
        vert.scale = scale;
        SDL_PushGPUVertexUniformData(commands, 0, &vert, sizeof(vert));
        sp::gpu::StarboxFragmentUniforms frag{};
        frag.lerp = lerp;
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
    }

    void pushSpacedust(SDL_GPUCommandBuffer* commands, const glm::mat4& projection,
        const glm::mat4& rotation, const glm::mat4& rotation_previous,
        const glm::vec3& camera_position, const glm::vec3& box_size,
        const glm::vec3& camera_delta, const glm::vec2& pixel_size,
        float min_streak, float max_streak,
        const glm::vec2& near_fade, const glm::vec2& far_fade)
    {
        sp::gpu::SpacedustVertexUniforms vert{};
        vert.projection = projection;
        vert.rotation = rotation;
        vert.rotationPrevious = rotation_previous;
        vert.cameraPosition = glm::vec4(camera_position, 0.0f);
        vert.boxSize = glm::vec4(box_size, 0.0f);
        vert.cameraDelta = glm::vec4(camera_delta, 0.0f);
        vert.pixelSizeAndStreaks = glm::vec4(pixel_size.x, pixel_size.y, min_streak, max_streak);
        vert.nearFade = glm::vec4(near_fade.x, near_fade.y, 0.0f, 0.0f);
        vert.farFade = glm::vec4(far_fade.x, far_fade.y, 0.0f, 0.0f);
        SDL_PushGPUVertexUniformData(commands, 0, &vert, sizeof(vert));
        sp::gpu::SpacedustFragmentUniforms frag{};
        frag.fogColor = glm::vec4(ShaderRegistry::getFogColor(), ShaderRegistry::getFogStrength());
        frag.fogDistance = ShaderRegistry::getFogDistance();
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
    }

    void pushParticles(SDL_GPUCommandBuffer* commands, const glm::mat4& projection,
        const glm::mat4& view)
    {
        sp::gpu::ParticlesVertexUniforms vert{};
        vert.projection = projection;
        vert.view = view;
        SDL_PushGPUVertexUniformData(commands, 0, &vert, sizeof(vert));
    }

    void pushWarp(SDL_GPUCommandBuffer* commands, float amount)
    {
        sp::gpu::WarpFragmentUniforms frag{};
        frag.amount = amount;
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
    }

    void pushGlitch(SDL_GPUCommandBuffer* commands, float magtitude, float delta)
    {
        sp::gpu::GlitchFragmentUniforms frag{};
        frag.magtitude = magtitude;
        frag.delta = delta;
        SDL_PushGPUFragmentUniformData(commands, 0, &frag, sizeof(frag));
    }

    glm::vec3 ambientDirection(const glm::vec3& target_worldspace)
    {
        return glm::normalize(
            (ShaderRegistry::getActiveCamera() + ShaderRegistry::ambient_light_offset) - target_worldspace);
    }

    glm::vec3 specularDirection(const glm::vec3& target_worldspace)
    {
        return glm::normalize(
            (ShaderRegistry::getActiveCamera() + ShaderRegistry::specular_light_offset) - target_worldspace);
    }

    void bindOneSampler(SDL_GPURenderPass* pass, SDL_GPUTexture* texture, SDL_GPUSampler* sampler)
    {
        SDL_GPUTextureSamplerBinding binding{texture, sampler};
        SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
    }

    void bindSamplers(SDL_GPURenderPass* pass, SDL_GPUTexture* const* textures,
        SDL_GPUSampler* sampler, unsigned int count)
    {
        SDL_GPUTextureSamplerBinding bindings[4];
        for (unsigned int n = 0; n < count && n < 4; n++)
        {
            bindings[n].texture = textures[n];
            bindings[n].sampler = sampler;
        }
        SDL_BindGPUFragmentSamplers(pass, 0, bindings, count);
    }

    bool resolveTexture(SDL_GPUDevice* device, sp::Texture* texture,
        SDL_GPUTexture*& out_texture, SDL_GPUSampler*& out_sampler, bool use_mipmaps)
    {
        auto basic = dynamic_cast<sp::BasicTexture*>(texture);
        if (!basic || !basic->getGpuTexture())
            return false;
        out_texture = basic->getGpuTexture();
        out_sampler = basic->getGpuSampler(use_mipmaps);
        return out_sampler != nullptr;
    }

    const char* shaderName(int shader_id)
    {
        // Mirrors ShaderRegistry::Shaders order for the GPU registry keys.
        switch (static_cast<ShaderRegistry::Shaders>(shader_id))
        {
        case ShaderRegistry::Shaders::Basic: return "basic";
        case ShaderRegistry::Shaders::BasicColor: return "basicColor";
        case ShaderRegistry::Shaders::Billboard: return "billboard";
        case ShaderRegistry::Shaders::Object: return "objectShader";
        case ShaderRegistry::Shaders::ObjectIllumination: return "objectShader:ILLUMINATION";
        case ShaderRegistry::Shaders::ObjectSpecular: return "objectShader:SPECULAR";
        case ShaderRegistry::Shaders::ObjectSpecularIllumination: return "objectShader:ILLUMINATION:SPECULAR";
        case ShaderRegistry::Shaders::ObjectNormal: return "objectShader:NORMAL";
        case ShaderRegistry::Shaders::ObjectIlluminationNormal: return "objectShader:ILLUMINATION:NORMAL";
        case ShaderRegistry::Shaders::ObjectSpecularNormal: return "objectShader:SPECULAR:NORMAL";
        case ShaderRegistry::Shaders::ObjectSpecularIlluminationNormal: return "objectShader:ILLUMINATION:SPECULAR:NORMAL";
        case ShaderRegistry::Shaders::Planet: return "planet";
        case ShaderRegistry::Shaders::Shield: return "shield";
        case ShaderRegistry::Shaders::Explosion: return "explosion";
        default: return "";
        }
    }

    void bindBuffersAndDraw(SDL_GPURenderPass* pass,
        SDL_GPUBuffer* const* vertex_buffers, unsigned int vertex_buffer_count,
        SDL_GPUBuffer* index_buffer, unsigned int index_count, unsigned int vertex_count)
    {
        SDL_GPUBufferBinding vertex_bindings[2];
        for (unsigned int n = 0; n < vertex_buffer_count && n < 2; n++)
        {
            vertex_bindings[n].buffer = vertex_buffers[n];
            vertex_bindings[n].offset = 0;
        }

        SDL_BindGPUVertexBuffers(pass, 0, vertex_bindings, vertex_buffer_count);
        if (index_buffer && index_count > 0)
        {
            SDL_GPUBufferBinding index_binding{index_buffer, 0};
            SDL_BindGPUIndexBuffer(pass, &index_binding, SDL_GPU_INDEXELEMENTSIZE_16BIT);
            SDL_DrawGPUIndexedPrimitives(pass, index_count, 1, 0, 0, 0);
        }
        else SDL_DrawGPUPrimitives(pass, vertex_count, 1, 0, 0);
    }

    void setViewportFromPixels(int x, int y, int w, int h)
    {
        sp::RenderTarget::setGpuViewport(x, y, w, h);
    }

    namespace
    {
        SDL_GPUBuffer* quad_vertex_buffer = nullptr;
        SDL_GPUBuffer* quad_index_buffer = nullptr;
        SDL_GPUBuffer* billboard_vertex_buffer = nullptr;
        SDL_GPUBuffer* billboard_index_buffer = nullptr;
        SDL_GPUBuffer* post_vertex_buffer = nullptr;
        SDL_GPUBuffer* post_index_buffer = nullptr;

        bool ensureQuadBuffers(SDL_GPUDevice* device)
        {
            if (quad_vertex_buffer && quad_index_buffer) return true;

            if (!quad_vertex_buffer)
            {
                SDL_GPUBufferCreateInfo info{};
                info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
                info.size = 4 * 20;
                quad_vertex_buffer = SDL_CreateGPUBuffer(device, &info);
            }

            if (!quad_index_buffer)
            {
                static const uint16_t indices[6] = {0, 2, 1, 0, 3, 2};
                quad_index_buffer = createStaticBuffer(device, indices, sizeof(indices), true);
            }

            return quad_vertex_buffer && quad_index_buffer;
        }
    }

    void drawQuad(SDL_GPUDevice* device, const sp::gpu::ShaderStages* stages,
        const void* quad_verts, SDL_GPUTexture* texture, SDL_GPUSampler* sampler,
        Blend blend, DepthWrite depth_write)
    {
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        if (!device || !pass || !stages || !quad_verts)
            return;
        SDL_GPUGraphicsPipeline* pipeline = getPipeline(device, stages, &quadLayout(),
            blend, depth_write, DepthTest::On, Cull::None, Topology::Triangles);
        if (!pipeline || !ensureQuadBuffers(device))
            return;
        if (!sp::gpu::uploadBufferDynamic(device, quad_vertex_buffer, 0, quad_verts, 4 * 20))
            return;
        pass = sp::RenderTarget::getGpuPass();
        if (!pass)
            return;
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        if (texture && sampler)
            bindOneSampler(pass, texture, sampler);
        SDL_GPUBuffer* vbos[1] = {quad_vertex_buffer};
        bindBuffersAndDraw(pass, vbos, 1, quad_index_buffer, 6, 4);
    }

    void drawBillboard(SDL_GPUDevice* device, const sp::gpu::ShaderStages* stages,
        SDL_GPUTexture* texture, SDL_GPUSampler* sampler, const glm::vec3& center,
        const glm::vec4& color, float light_intensity, const glm::vec2& proximity_fade,
        float rotation, Blend blend, DepthWrite depth_write, bool face_camera)
    {
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        if (!device || !pass || !commands || !stages || !texture || !sampler)
            return;

        struct BillboardVert { glm::vec3 position; glm::vec2 uv; };
        static const BillboardVert vertices[4] = {
            {{0, 0, 0}, {0, 1}},
            {{0, 0, 0}, {1, 1}},
            {{0, 0, 0}, {1, 0}},
            {{0, 0, 0}, {0, 0}}
        };
        static const uint16_t indices[6] = {0, 2, 1, 0, 3, 2};
        if (!billboard_vertex_buffer)
            billboard_vertex_buffer = createStaticBuffer(device, vertices, sizeof(vertices), false);
        if (!billboard_index_buffer)
            billboard_index_buffer = createStaticBuffer(device, indices, sizeof(indices), true);
        if (!billboard_vertex_buffer || !billboard_index_buffer) return;

        SDL_GPUGraphicsPipeline* pipeline = getPipeline(device, stages, &quadLayout(),
            blend, depth_write, DepthTest::On, Cull::None, Topology::Triangles);
        if (!pipeline) return;

        auto model = glm::translate(glm::mat4(1.0f), center);
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        pushBillboard(commands, model, color, light_intensity, proximity_fade, rotation, face_camera);
        bindOneSampler(pass, texture, sampler);
        SDL_GPUBuffer* vbos[1] = {billboard_vertex_buffer};
        bindBuffersAndDraw(pass, vbos, 1, billboard_index_buffer, 6, 4);
    }

    void drawNebulaBatch(SDL_GPUDevice* device, const sp::gpu::ShaderStages* stages,
        NebulaBatchBuffer& buffers, const NebulaBatchVertex* verts, unsigned int vertex_count,
        const uint16_t* indices, unsigned int index_count,
        SDL_GPUTexture* texture, SDL_GPUSampler* sampler,
        const glm::vec2& proximity_fade, Blend blend, DepthWrite depth_write)
    {
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        if (!device || !pass || !commands || !stages || !texture || !sampler
            || !verts || !vertex_count || !indices || !index_count)
            return;

        const unsigned int vertex_bytes = vertex_count * static_cast<unsigned int>(sizeof(NebulaBatchVertex));
        const unsigned int index_bytes = index_count * sizeof(uint16_t);
        auto ensure = [device](SDL_GPUBuffer*& buffer, unsigned int& capacity, unsigned int needed, bool index_buffer)
        {
            // Release buffer if already held but not large enough for the batch
            if (buffer)
            {
                if (capacity >= needed) return true;
                SDL_ReleaseGPUBuffer(device, buffer);
            };
            buffer = nullptr;
            capacity = 0;

            SDL_GPUBufferCreateInfo info{};
            info.usage = index_buffer
                ? SDL_GPU_BUFFERUSAGE_INDEX
                : SDL_GPU_BUFFERUSAGE_VERTEX;
            info.size = needed;

            buffer = SDL_CreateGPUBuffer(device, &info);
            if (!buffer) return false;

            capacity = needed;

            return true;
        };
        if (!ensure(buffers.vertex_buffer, buffers.vertex_bytes, vertex_bytes, false)
            || !ensure(buffers.index_buffer, buffers.index_bytes, index_bytes, true)
        ) return;

        // Each upload suspends/resumes the render pass. Re-bind everything
        // after both uploads, on the resumed pass.
        if (!sp::gpu::uploadBufferDynamic(device, buffers.vertex_buffer, 0, verts, vertex_bytes)
            || !sp::gpu::uploadBufferDynamic(device, buffers.index_buffer, 0, indices, index_bytes)
        ) return;
        pass = sp::RenderTarget::getGpuPass();
        commands = sp::RenderTarget::getGpuCommands();

        if (!pass || !commands) return;

        SDL_GPUGraphicsPipeline* pipeline = getPipeline(device, stages, &nebulaLayout(),
            blend, depth_write, DepthTest::On, Cull::None, Topology::Triangles
        );
        if (!pipeline) return;

        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        pushNebulaBatch(commands, proximity_fade);
        bindOneSampler(pass, texture, sampler);
        SDL_GPUBuffer* vbos[1] = {buffers.vertex_buffer};

        bindBuffersAndDraw(pass, vbos, 1, buffers.index_buffer, index_count, 0);
    }

    void drawPostQuad(SDL_GPUDevice* device, const sp::gpu::ShaderStages* stages,
        SDL_GPUTexture* texture, SDL_GPUSampler* sampler, bool glitch,
        float value0, float value1)
    {
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        if (!device || !pass || !commands || !stages || !texture || !sampler)
            return;
        struct PostVert { glm::vec2 position; glm::vec2 uv; };
#ifdef SP_WITH_WEBGPU
        // WebGPU's Y axis is opposite to the native SDL backends, so WGSL
        // conversion flips gl_Position.y. Flip V so the post-processed scene
        // isn't presented upside down.
        static const PostVert vertices[4] = {
            {{-1, -1}, {0, 0}},
            {{-1,  1}, {0, 1}},
            {{ 1, -1}, {1, 0}},
            {{ 1,  1}, {1, 1}}
        };
#else
        static const PostVert vertices[4] = {
            {{-1, -1}, {0, 1}},
            {{-1,  1}, {0, 0}},
            {{ 1, -1}, {1, 1}},
            {{ 1,  1}, {1, 0}}
        };
#endif
        static const uint16_t indices[6] = {0, 1, 2, 1, 3, 2};
        if (!post_vertex_buffer)
        {
            SDL_GPUBufferCreateInfo info{};
            info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
            info.size = sizeof(vertices);
            post_vertex_buffer = SDL_CreateGPUBuffer(device, &info);
        }
        if (!post_index_buffer)
            post_index_buffer = createStaticBuffer(device, indices, sizeof(indices), true);

        if (!post_vertex_buffer || !post_index_buffer) return;

        SDL_GPUGraphicsPipeline* pipeline = getPipeline(device, stages, &postLayout(),
            Blend::Opaque, DepthWrite::Off, DepthTest::Off, Cull::None, Topology::Triangles);
        if (!pipeline || !sp::gpu::uploadBufferDynamic(device, post_vertex_buffer, 0,
                vertices, sizeof(vertices)))
            return;

        pass = sp::RenderTarget::getGpuPass();
        if (!pass) return;

        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        bindOneSampler(pass, texture, sampler);

        // Select a full-screen shader to apply.
        if (glitch) pushGlitch(commands, value0, value1);
        else pushWarp(commands, value0);

        SDL_GPUBuffer* vbos[1] = {post_vertex_buffer};
        bindBuffersAndDraw(pass, vbos, 1, post_index_buffer, 6, 4);
    }

    bool drawPostQuadCustom(
        SDL_GPUDevice* device,
        const sp::gpu::ShaderStages* stages,
        SDL_GPUTexture* const* textures,
        SDL_GPUSampler* const* samplers,
        unsigned int texture_count,
        const void* fragment_uniforms,
        unsigned int fragment_uniform_size,
        Blend blend,
        DepthWrite depth_write
    )
    {
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();

        // If we don't have anything or anywhere to process, don't bother.
        if (!device || !pass || !commands || !stages || !textures || !samplers
            || texture_count == 0 || texture_count > 16
            || !fragment_uniforms || fragment_uniform_size == 0)
            return false;

        // Draw a big quad.
        struct PostVert { glm::vec2 position; glm::vec2 uv; };
#ifdef SP_WITH_WEBGPU
        // WebGPU's Y axis is opposite to the native SDL backends, so WGSL
        // conversion flips gl_Position.y. Flip V so the post-processed scene
        // isn't presented upside down.
        static const PostVert vertices[4] =
        {
            {{-1, -1}, {0, 0}},
            {{-1,  1}, {0, 1}},
            {{ 1, -1}, {1, 0}},
            {{ 1,  1}, {1, 1}}
        };
#else
        static const PostVert vertices[4] =
        {
            {{-1, -1}, {0, 1}},
            {{-1,  1}, {0, 0}},
            {{ 1, -1}, {1, 1}},
            {{ 1,  1}, {1, 0}}
        };
#endif

        // Build a buffer.
        static const uint16_t indices[6] = {0, 1, 2, 1, 3, 2};
        if (!post_vertex_buffer)
            post_vertex_buffer = createStaticBuffer(device, vertices, sizeof(vertices), false);
        if (!post_index_buffer)
            post_index_buffer = createStaticBuffer(device, indices, sizeof(indices), true);

        // If we don't have buffers to process, don't bother.
        if (!post_vertex_buffer || !post_index_buffer) return false;

        SDL_GPUGraphicsPipeline* pipeline = getPipeline(
            device, stages, &postLayout(), blend, depth_write, DepthTest::Off,
            Cull::None, Topology::Triangles
        );

        // If we still don't have a pipeline, don't bother.
        if (!pipeline) return false;

        // Install the quad into the pass.
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_GPUTextureSamplerBinding bindings[16];
        for (unsigned int n = 0; n < texture_count; n++)
        {
            bindings[n].texture = textures[n];
            bindings[n].sampler = samplers[n];
        }
        SDL_BindGPUFragmentSamplers(pass, 0, bindings, texture_count);
        SDL_PushGPUFragmentUniformData(commands, 0, fragment_uniforms, fragment_uniform_size);
        SDL_GPUBufferBinding vb{post_vertex_buffer, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_GPUBufferBinding ib{post_index_buffer, 0};
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_16BIT);
        SDL_DrawGPUIndexedPrimitives(pass, 6, 1, 0, 0, 0);
        return true;
    }

    bool ensureSplitBuffers(SDL_GPUDevice* device, DynamicSplitDraw& buffers,
        unsigned int position_bytes, unsigned int uv_bytes, unsigned int index_bytes)
    {
        auto ensure = [&](SDL_GPUBuffer*& slot, unsigned int& cap, unsigned int need, bool index)
        {
            if (slot && cap >= need) return true;

            if (slot)
            {
                SDL_ReleaseGPUBuffer(device, slot);
                slot = nullptr;
                cap = 0;
            }

            if (!need) return true;

            SDL_GPUBufferCreateInfo info{};
            info.usage = index ? SDL_GPU_BUFFERUSAGE_INDEX : SDL_GPU_BUFFERUSAGE_VERTEX;
            info.size = need;
            slot = SDL_CreateGPUBuffer(device, &info);

            if (slot) cap = need;

            return slot != nullptr;
        };
        return ensure(buffers.positions, buffers.position_bytes, position_bytes, false)
            && ensure(buffers.uvs, buffers.uv_bytes, uv_bytes, false)
            && ensure(buffers.indices, buffers.index_bytes, index_bytes, true);
    }

    bool uploadSplitBuffers(SDL_GPUDevice* device, DynamicSplitDraw& buffers,
        const void* positions, unsigned int position_bytes,
        const void* uvs, unsigned int uv_bytes,
        const void* indices, unsigned int index_bytes)
    {
        if (positions && position_bytes)
        {
            if (!buffers.positions || position_bytes > buffers.position_bytes)
                return false;
            if (!sp::gpu::uploadBufferDynamic(device, buffers.positions, 0, positions, position_bytes))
                return false;
        }
        if (uvs && uv_bytes)
        {
            if (!buffers.uvs || uv_bytes > buffers.uv_bytes)
                return false;
            if (!sp::gpu::uploadBufferDynamic(device, buffers.uvs, 0, uvs, uv_bytes))
                return false;
        }
        if (indices && index_bytes)
        {
            if (!buffers.indices || index_bytes > buffers.index_bytes)
                return false;
            if (!sp::gpu::uploadBufferDynamic(device, buffers.indices, 0, indices, index_bytes))
                return false;
        }
        return true;
    }

    void drawSplitBuffers(SDL_GPURenderPass* pass, const sp::gpu::ShaderStages* stages,
        const VertexInputLayout* layout, const DynamicSplitDraw& buffers,
        unsigned int index_count, unsigned int vertex_count,
        Blend blend, DepthWrite depth_write, Topology topology)
    {
        SDL_GPUDevice* device = sp::gpu::getDevice();
        if (!device || !pass || !stages) return;

        SDL_GPUGraphicsPipeline* pipeline = getPipeline(device, stages, layout,
            blend, depth_write, DepthTest::On, Cull::Back, topology);
        if (!pipeline) return;

        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_GPUBuffer* vbos[2] = {buffers.positions, buffers.uvs};
        bindBuffersAndDraw(pass, vbos, 2,
            index_count ? buffers.indices : nullptr,
            index_count, vertex_count
        );
    }

    GpuCubemap::GpuCubemap(const char* directory)
    {
        if (!sp::gpu::isAvailable())
            return;
        device = sp::gpu::getDevice();
        static const char* faces[6] = {"right.png", "left.png", "top.png", "bottom.png", "front.png", "back.png"};
        std::vector<glm::u8vec4> pixels;
        glm::ivec2 face_size{0};
        for (int face = 0; face < 6; face++)
        {
            string name = string(directory) + "/" + faces[face];
            auto stream = getResourceStream(name);
            sp::Image image;
            if (!stream || !image.loadFromStream(stream))
            {
                LOG(Warning, "[gpu-cubemap] Failed to load texture: ", name);
                image = sp::Image({8, 8}, {255, 0, 255, 128});
            }
            if (face == 0)
                face_size = image.getSize();
            else if (image.getSize() != face_size)
            {
                LOG(Warning, "[gpu-cubemap] Face size mismatch: ", name);
                return;
            }
            size_t base = pixels.size();
            pixels.resize(base + static_cast<size_t>(face_size.x * face_size.y));
            std::memcpy(pixels.data() + base, image.getPtr(),
                static_cast<size_t>(face_size.x * face_size.y) * sizeof(glm::u8vec4));
        }

        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_CUBE;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = static_cast<Uint32>(face_size.x);
        info.height = static_cast<Uint32>(face_size.y);
        info.layer_count_or_depth = 6;
        info.num_levels = 1;
        info.sample_count = SDL_GPU_SAMPLECOUNT_1;

        texture = SDL_CreateGPUTexture(device, &info);
        if (!texture)
        {
            LOG(Error, "[gpu-cubemap] SDL_CreateGPUTexture failed: ", SDL_GetError());
            return;
        }
        size_t face_bytes = static_cast<size_t>(face_size.x * face_size.y) * sizeof(glm::u8vec4);

        SDL_GPUTransferBufferCreateInfo transfer_info{};
        transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        transfer_info.size = static_cast<Uint32>(face_bytes * 6);

        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &transfer_info);
        if (!transfer)
        {
            SDL_ReleaseGPUTexture(device, texture);
            texture = nullptr;
            return;
        }

        void* mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
        if (!mapped)
        {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            SDL_ReleaseGPUTexture(device, texture);
            texture = nullptr;
            return;
        }

        std::memcpy(mapped, pixels.data(), face_bytes * 6);
        SDL_UnmapGPUTransferBuffer(device, transfer);

        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
        if (!commands)
        {
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            SDL_ReleaseGPUTexture(device, texture);
            texture = nullptr;
            return;
        }

        SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);

        for (int face = 0; face < 6; face++)
        {
            SDL_GPUTextureTransferInfo source{};
            source.transfer_buffer = transfer;
            source.offset = static_cast<Uint32>(face_bytes * face);
            source.pixels_per_row = static_cast<Uint32>(face_size.x);
            source.rows_per_layer = static_cast<Uint32>(face_size.y);
            SDL_GPUTextureRegion dest{};
            dest.texture = texture;
            dest.layer = static_cast<Uint32>(face);
            dest.w = static_cast<Uint32>(face_size.x);
            dest.h = static_cast<Uint32>(face_size.y);
            dest.d = 1;
            SDL_UploadToGPUTexture(pass, &source, &dest, false);
        }
        SDL_EndGPUCopyPass(pass);

        if (!SDL_SubmitGPUCommandBuffer(commands))
        {
            SDL_ReleaseGPUTexture(device, texture);
            texture = nullptr;
        }

        SDL_ReleaseGPUTransferBuffer(device, transfer);

        LOG(Info, "[gpu-cubemap] Loaded cubemap: ", directory);
    }

    GpuCubemap::~GpuCubemap()
    {
        if (texture && device && sp::gpu::isAvailable())
            SDL_ReleaseGPUTexture(device, texture);
    }
}
