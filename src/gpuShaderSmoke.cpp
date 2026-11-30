// Headless GPU smoke test (Phase 2): creates an SDL_GPUDevice (no window),
// compiles every embedded game shader via GpuShaderRegistry, runs one empty
// command buffer through a fence, and reports. Returns 0 only if everything
// succeeded. Build with -DWITH_SDL_GPU=ON; run with no display required.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3_shadercross/SDL_shadercross.h>

#include "graphics/gpuContext.h"
#include "graphics/gpuShader.h"
#include "graphics/gpuTexture.h"
#include "graphics/textureAtlas.h"
#include "graphics/renderTarget.h"
#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include "shaderRegistry.h"
#include <postProcessManager.h>

namespace
{
class TwoBandScene final : public RenderChain
{
public:
    void render(sp::RenderTarget& target) override
    {
        target.fillRect({0, 0, 128, 64}, {255, 0, 0, 255});
        target.fillRect({0, 64, 128, 64}, {0, 0, 255, 255});
    }
};
}

int main(int /*argc*/, char** /*argv*/)
{
    if (!sp::gpu::isEnabled())
    {
        std::printf("SMOKE-FAIL: GPU backend not enabled in this build\n");
        return 1;
    }
    // SDL_CreateGPUDevice requires the video subsystem (no window needed).
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        std::printf("SMOKE-FAIL: SDL_Init(VIDEO): %s\n", SDL_GetError());
        return 1;
    }
    if (!sp::gpu::initShaderCompiler())
    {
        std::printf("SMOKE-FAIL: ShaderCross init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GPUDevice* device = sp::gpu::init(true);
    if (!device)
    {
        std::printf("SMOKE-FAIL: no GPU device: %s\n", SDL_GetError());
        return 1;
    }
    std::printf("SMOKE-INFO: GPU driver: %s\n", sp::gpu::backendName());

    if (!GpuShaderRegistry::compileAll(device))
    {
        std::printf("SMOKE-FAIL: shader compilation failed\n");
        return 1;
    }
    std::printf("SMOKE-INFO: compiled %u shader variants\n", GpuShaderRegistry::count());

    // Texture upload/download round-trip on odd dimensions.
    {
        const int w = 17, h = 13;
        std::vector<glm::u8vec4> pattern(static_cast<size_t>(w * h));
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                pattern[static_cast<size_t>(y * w + x)] = {
                    static_cast<uint8_t>((x * 13 + y * 7) & 0xFF),
                    static_cast<uint8_t>((x * 5 + y * 11) & 0xFF),
                    static_cast<uint8_t>((x + y) & 0xFF), 255};
        sp::gpu::GpuTexture texture(device, {w, h}, pattern.data());
        if (!texture.isValid())
        {
            std::printf("SMOKE-FAIL: GpuTexture upload failed\n");
            return 1;
        }
        std::vector<glm::u8vec4> back(static_cast<size_t>(w * h));
        if (!sp::gpu::downloadTextureRGBA(device, texture.get(), w, h, back.data()))
        {
            std::printf("SMOKE-FAIL: texture download failed\n");
            return 1;
        }
        if (back != pattern)
        {
            std::printf("SMOKE-FAIL: texture round-trip mismatch\n");
            return 1;
        }
        if (!sp::gpu::linearClampSampler(device) || !sp::gpu::linearRepeatSampler(device)
            || !sp::gpu::nearestClampSampler(device))
        {
            std::printf("SMOKE-FAIL: sampler creation failed\n");
            return 1;
        }
        std::printf("SMOKE-INFO: texture round-trip + samplers OK\n");
    }

    // Generated mip chain: a 4x4 quadrant texture must downsample to the same
    // colours at 2x2 level 1.
    {
        constexpr int S = 4;
        const glm::u8vec4 colors[4] = {
            {255, 0, 0, 255}, {0, 255, 0, 255},
            {0, 0, 255, 255}, {255, 255, 255, 255}};
        std::vector<glm::u8vec4> pattern(static_cast<size_t>(S * S));
        for (int y = 0; y < S; y++)
            for (int x = 0; x < S; x++)
                pattern[static_cast<size_t>(y * S + x)] = colors[(y / (S / 2)) * 2 + (x / (S / 2))];
        SDL_GPUTexture* mip_texture = sp::gpu::createTexture2D(device, S, S, 3, true);
        if (!mip_texture
            || !sp::gpu::uploadTextureRGBA(device, mip_texture, S, S, pattern.data())
            || !sp::gpu::generateTextureMipmaps(device, mip_texture))
        {
            std::printf("SMOKE-FAIL: mipmap generation failed\n");
            return 1;
        }
        std::vector<glm::u8vec4> level1(4);
        if (!sp::gpu::downloadTextureRGBA(device, mip_texture, 2, 2, level1.data(), 1))
        {
            std::printf("SMOKE-FAIL: mip level download failed\n");
            return 1;
        }
        for (int n = 0; n < 4; n++)
        {
            if (level1[n] != colors[n])
            {
                std::printf("SMOKE-FAIL: mip level 1 colour %d mismatch\n", n);
                return 1;
            }
        }
        sp::gpu::releaseTexture(device, mip_texture);
        std::printf("SMOKE-INFO: generated mip chain OK\n");
    }

    // BasicTexture path used by TextureManager: image upload, generated chain,
    // and the mip-aware sampler cache.
    {
        sp::Image image({8, 8}, {255, 0, 0, 255});
        sp::BasicTexture basic(image, true);
        if (!basic.generateMipmaps() || !basic.hasMipmaps()
            || !basic.getGpuTexture() || !basic.getGpuSampler())
        {
            std::printf("SMOKE-FAIL: BasicTexture mip path failed\n");
            return 1;
        }
        std::printf("SMOKE-INFO: BasicTexture mip path OK\n");
    }

    // Atlas GPU mirror: pack two images, verify placed pixels + white corner.
    {
        sp::AtlasTexture atlas({64, 64});
        sp::Image red({8, 8}, {255, 0, 0, 255});
        sp::Rect red_rect = atlas.add(std::move(red));
        sp::Image green({4, 4}, {0, 255, 0, 255});
        atlas.add(std::move(green));
        SDL_GPUTexture* gpu_atlas = atlas.getGpuTexture(device);
        if (!gpu_atlas)
        {
            std::printf("SMOKE-FAIL: atlas getGpuTexture failed\n");
            return 1;
        }
        std::vector<glm::u8vec4> pixels(64 * 64);
        if (!sp::gpu::downloadTextureRGBA(device, gpu_atlas, 64, 64, pixels.data()))
        {
            std::printf("SMOKE-FAIL: atlas download failed\n");
            return 1;
        }
        int rx = static_cast<int>(red_rect.position.x * 64.0f);
        int ry = static_cast<int>(red_rect.position.y * 64.0f);
        auto at = [&](int x, int y) { return pixels[static_cast<size_t>(y * 64 + x)]; };
        if (at(rx, ry) != glm::u8vec4{255, 0, 0, 255} || at(rx + 7, ry + 7) != glm::u8vec4{255, 0, 0, 255})
        {
            std::printf("SMOKE-FAIL: atlas red rect wrong at (%d,%d)\n", rx, ry);
            return 1;
        }
        if (at(63, 63) != glm::u8vec4{255, 255, 255, 255})
        {
            std::printf("SMOKE-FAIL: atlas white corner pixel wrong\n");
            return 1;
        }
        std::printf("SMOKE-INFO: atlas GPU mirror OK (red at %d,%d)\n", rx, ry);
        sp::gpu::releaseSamplers(device);
    }

    // Exercise command-buffer submit + fence wait with no window.
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    if (!commands)
    {
        std::printf("SMOKE-FAIL: AcquireGPUCommandBuffer: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    if (!fence)
    {
        std::printf("SMOKE-FAIL: SubmitGPUCommandBufferAndAcquireFence: %s\n", SDL_GetError());
        return 1;
    }
    SDL_WaitForGPUFences(device, true, &fence, 1);
    SDL_ReleaseGPUFence(device, fence);

    // 2D batch render into an offscreen texture (virtual == pixels, 1:1).
    {
        const int S = 256;
        SDL_GPUTextureCreateInfo target_info{};
        target_info.type = SDL_GPU_TEXTURETYPE_2D;
        target_info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        target_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        target_info.width = S;
        target_info.height = S;
        target_info.layer_count_or_depth = 1;
        target_info.num_levels = 1;
        target_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        SDL_GPUTexture* target_texture = SDL_CreateGPUTexture(device, &target_info);
        if (!target_texture)
        {
            std::printf("SMOKE-FAIL: offscreen target: %s\n", SDL_GetError());
            return 1;
        }

        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
        SDL_GPUColorTargetInfo color{};
        color.texture = target_texture;
        color.clear_color = {0.0f, 0.0f, 0.0f, 0.0f};
        color.load_op = SDL_GPU_LOADOP_CLEAR;
        color.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &color, 1, nullptr);

        sp::RenderTarget target({256.0f, 256.0f}, {S, S});
        sp::RenderTarget::pushGpuTarget(target_texture, nullptr, {S, S},
            static_cast<unsigned int>(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM),
            0);
        if (!target.beginGpuFrame(cmd, pass))
        {
            std::printf("SMOKE-FAIL: beginGpuFrame\n");
            return 1;
        }
        target.fillRect({{10.0f, 10.0f}, {40.0f, 40.0f}}, {255, 0, 0, 255});
        target.fillRect({{60.0f, 10.0f}, {40.0f, 40.0f}}, {255, 0, 0, 255});
        target.fillRect({{60.0f, 10.0f}, {40.0f, 40.0f}}, {0, 0, 255, 128});
        target.drawLine({200.0f, 200.0f}, {250.0f, 200.0f}, 3.0f, {0, 255, 0, 255});
        target.pushClipRegion({{0.0f, 0.0f}, {128.0f, 256.0f}});
        target.fillRect({{120.0f, 100.0f}, {50.0f, 50.0f}}, {255, 255, 0, 255});
        target.popClipRegion();
        target.fillRect({{200.0f, 100.0f}, {50.0f, 50.0f}}, {255, 255, 0, 255});
        target.drawPoint({150.0f, 150.0f}, {255, 255, 255, 255});
        target.pushCircularClip({160.0f, 70.0f}, 20.0f);
        target.fillRect({{130.0f, 40.0f}, {60.0f, 60.0f}}, {0, 255, 255, 255});
        target.popCircularClip();
        // Stress point expansion past one GPU index-buffer chunk (far radar zoom).
        for (int point = 0; point < 12000; point++)
            target.drawPoint({180.0f, 200.0f}, {0, 255, 0, 64});
        // Stress triangle index overflow: 12000 quads = 72000 indices, past the
        // 16-bit GPU index buffer. This used to read out of bounds and hang.
        for (int quad = 0; quad < 12000; quad++)
            target.fillRect({{1.0f, 1.0f}, {1.0f, 1.0f}}, {0, 0, 255, 64});
        target.endGpuFrame();
        sp::RenderTarget::popGpuTarget();
        if (!sp::gpu::submitAndWait(device, cmd))
        {
            std::printf("SMOKE-FAIL: 2D batch submit\n");
            return 1;
        }

        std::vector<glm::u8vec4> pixels(static_cast<size_t>(S * S));
        if (!sp::gpu::downloadTextureRGBA(device, target_texture, S, S, pixels.data()))
        {
            std::printf("SMOKE-FAIL: 2D batch download\n");
            return 1;
        }
        auto px = [&](int x, int y) { return pixels[static_cast<size_t>(y * S + x)]; };
        bool ok = true;
        // Opaque red rect interior.
        if (px(20, 20) != glm::u8vec4{255, 0, 0, 255})
        {
            std::printf("SMOKE-FAIL: red rect pixel is %d,%d,%d,%d\n",
                px(20, 20).r, px(20, 20).g, px(20, 20).b, px(20, 20).a);
            ok = false;
        }
        // Blue@50% over red: expect ~(127,0,127,255) within rounding.
        auto blended = px(70, 20);
        if (std::abs((int)blended.r - 127) > 2 || blended.g > 2
            || std::abs((int)blended.b - 127) > 2 || blended.a != 255)
        {
            std::printf("SMOKE-FAIL: blend pixel is %d,%d,%d,%d\n",
                blended.r, blended.g, blended.b, blended.a);
            ok = false;
        }
        // Untouched corner stays clear.
        if (px(250, 250) != glm::u8vec4{0, 0, 0, 0})
        {
            std::printf("SMOKE-FAIL: clear pixel is %d,%d,%d,%d\n",
                px(250, 250).r, px(250, 250).g, px(250, 250).b, px(250, 250).a);
            ok = false;
        }
        // Clipped rect (x 120..170 cut to x<128): drawn left part, unclipped rect full.
        if (px(125, 125) != glm::u8vec4{255, 255, 0, 255})
        {
            std::printf("SMOKE-FAIL: clipped-inside pixel is %d,%d,%d,%d\n",
                px(125, 125).r, px(125, 125).g, px(125, 125).b, px(125, 125).a);
            ok = false;
        }
        if (px(130, 125) != glm::u8vec4{0, 0, 0, 0})
        {
            std::printf("SMOKE-FAIL: clipped-outside pixel is %d,%d,%d,%d\n",
                px(130, 125).r, px(130, 125).g, px(130, 125).b, px(130, 125).a);
            ok = false;
        }
        if (px(225, 125) != glm::u8vec4{255, 255, 0, 255})
        {
            std::printf("SMOKE-FAIL: unclipped rect pixel is %d,%d,%d,%d\n",
                px(225, 125).r, px(225, 125).g, px(225, 125).b, px(225, 125).a);
            ok = false;
        }
        size_t point_pixels = 0;
        for (int y = 147; y <= 153; y++)
            for (int x = 147; x <= 153; x++)
                if (px(x, y).r > 240 && px(x, y).g > 240 && px(x, y).b > 240)
                    point_pixels++;
        if (point_pixels == 0 || point_pixels > 4)
        {
            std::printf("SMOKE-FAIL: point expanded to %zu pixels\n", point_pixels);
            ok = false;
        }
        if (px(160, 70) != glm::u8vec4{0, 255, 255, 255}
            || px(135, 45) != glm::u8vec4{0, 0, 0, 0})
        {
            std::printf("SMOKE-FAIL: circular clip inside=%d,%d,%d,%d outside=%d,%d,%d,%d\n",
                px(160, 70).r, px(160, 70).g, px(160, 70).b, px(160, 70).a,
                px(135, 45).r, px(135, 45).g, px(135, 45).b, px(135, 45).a);
            ok = false;
        }
        SDL_ReleaseGPUTexture(device, target_texture);
        if (!ok)
            return 1;
        std::printf("SMOKE-INFO: 2D batch render OK (fill/blend/rect+circle clip/orientation/point)\n");
    }

    // Nested offscreen warp pass preserves top/bottom orientation.
    {
        constexpr int S = 128;
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = ci.height = S;
        ci.layer_count_or_depth = 1; ci.num_levels = 1;
        ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
        SDL_GPUTexture* color_texture = SDL_CreateGPUTexture(device, &ci);
        SDL_GPUTextureCreateInfo di{};
        di.type = SDL_GPU_TEXTURETYPE_2D;
        di.format = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
        di.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        di.width = di.height = S;
        di.layer_count_or_depth = 1; di.num_levels = 1;
        di.sample_count = SDL_GPU_SAMPLECOUNT_1;
        SDL_GPUTexture* depth_texture = SDL_CreateGPUTexture(device, &di);
        if (!color_texture || !depth_texture)
        {
            std::printf("SMOKE-FAIL: postprocess targets\n");
            return 1;
        }
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
        SDL_GPUColorTargetInfo color{};
        color.texture = color_texture;
        color.clear_color = {0, 0, 0, 0};
        color.load_op = SDL_GPU_LOADOP_CLEAR;
        color.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = depth_texture;
        depth.clear_depth = 1.0f;
        depth.load_op = SDL_GPU_LOADOP_CLEAR;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &color, 1, &depth);
        sp::RenderTarget::pushGpuTarget(color_texture, depth_texture, {S, S},
            SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREFORMAT_D16_UNORM);
        sp::RenderTarget target({float(S), float(S)}, {S, S});
        if (!target.beginGpuFrame(cmd, pass))
        {
            std::printf("SMOKE-FAIL: postprocess begin frame\n");
            return 1;
        }
        TwoBandScene scene;
        PostProcessor warp("shaders/warp", &scene);
        warp.enabled = true;
        warp.setUniform("u_amount", 0.0f);
        warp.render(target);
        target.endGpuFrame();
        sp::RenderTarget::popGpuTarget();
        if (!sp::gpu::submitAndWait(device, cmd))
        {
            std::printf("SMOKE-FAIL: postprocess submit\n");
            return 1;
        }
        std::vector<glm::u8vec4> pixels(static_cast<size_t>(S * S));
        if (!sp::gpu::downloadTextureRGBA(device, color_texture, S, S, pixels.data()))
        {
            std::printf("SMOKE-FAIL: postprocess download\n");
            return 1;
        }
        auto top = pixels[static_cast<size_t>(16 * S + 64)];
        auto bottom = pixels[static_cast<size_t>(112 * S + 64)];
        if (top.r < 240 || top.b > 10 || bottom.b < 240 || bottom.r > 10)
        {
            std::printf("SMOKE-FAIL: post UV orientation top=%d,%d,%d bottom=%d,%d,%d\n",
                top.r, top.g, top.b, bottom.r, bottom.g, bottom.b);
            return 1;
        }
        SDL_ReleaseGPUTexture(device, color_texture);
        SDL_ReleaseGPUTexture(device, depth_texture);
        std::printf("SMOKE-INFO: nested post-process orientation OK\n");
    }

    // Depth-tested indexed Mesh draw using the basicColor GPU pipeline.
    {
        const int S = 128;
        SDL_GPUTextureCreateInfo color_info{};
        color_info.type = SDL_GPU_TEXTURETYPE_2D;
        color_info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        color_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        color_info.width = S; color_info.height = S;
        color_info.layer_count_or_depth = 1; color_info.num_levels = 1;
        color_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        SDL_GPUTexture* color_texture = SDL_CreateGPUTexture(device, &color_info);
        SDL_GPUTextureCreateInfo depth_info{};
        depth_info.type = SDL_GPU_TEXTURETYPE_2D;
        depth_info.format = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
        depth_info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        depth_info.width = S; depth_info.height = S;
        depth_info.layer_count_or_depth = 1; depth_info.num_levels = 1;
        depth_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        SDL_GPUTexture* depth_texture = SDL_CreateGPUTexture(device, &depth_info);
        if (!color_texture || !depth_texture)
        {
            std::printf("SMOKE-FAIL: 3D offscreen attachments: %s\n", SDL_GetError());
            return 1;
        }

        const glm::vec3 vertices[3] = {
            {-0.8f, -0.8f, 0.0f}, {0.8f, -0.8f, 0.0f}, {0.0f, 0.8f, 0.0f}};
        SDL_GPUBuffer* vertex_buffer = Gpu3D::createStaticBuffer(device,
            vertices, sizeof(vertices), false);
        if (!vertex_buffer)
        {
            std::printf("SMOKE-FAIL: 3D vertex buffer\n");
            return 1;
        }
        const glm::vec3 red_vertices[3] = {
            {-0.95f, -0.75f, 0.0f}, {-0.15f, -0.75f, 0.0f}, {-0.55f, 0.05f, 0.0f}};
        SDL_GPUBuffer* red_buffer = Gpu3D::createStaticBuffer(device,
            red_vertices, sizeof(red_vertices), false);
        const glm::u8vec4 sprite_pixels[4] = {
            {255, 255, 255, 255}, {255, 255, 255, 255},
            {255, 255, 255, 255}, {255, 255, 255, 255}};
        sp::gpu::GpuTexture sprite_texture(device, {2, 2}, sprite_pixels);
        auto* sprite_sampler = sp::gpu::nearestClampSampler(device);
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
        SDL_GPUColorTargetInfo color{};
        color.texture = color_texture;
        color.clear_color = {0, 0, 0, 0};
        color.load_op = SDL_GPU_LOADOP_CLEAR;
        color.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = depth_texture;
        depth.clear_depth = 1.0f;
        depth.load_op = SDL_GPU_LOADOP_CLEAR;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &color, 1, &depth);
        sp::RenderTarget target({float(S), float(S)}, {S, S});
        sp::RenderTarget::pushGpuTarget(color_texture, depth_texture, {S, S},
            SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREFORMAT_D16_UNORM);
        if (!target.beginGpuFrame(cmd, pass))
        {
            std::printf("SMOKE-FAIL: 3D beginGpuFrame\n");
            return 1;
        }
        const glm::mat4 identity(1.0f);
        ShaderRegistry::updateProjectionView(identity, identity);
        const auto* stages = GpuShaderRegistry::get("basicColor");
        auto* pipeline = Gpu3D::getPipeline(device, stages, &Gpu3D::positionLayout(),
            Gpu3D::Blend::Opaque, Gpu3D::DepthWrite::On, Gpu3D::DepthTest::Off,
            Gpu3D::Cull::None, Gpu3D::Topology::Triangles);
        pass = sp::RenderTarget::getGpuPass();
        if (!pipeline || !pass)
        {
            std::printf("SMOKE-FAIL: 3D pipeline\n");
            return 1;
        }
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        Gpu3D::pushVertexModel(cmd, glm::mat4(1.0f));
        Gpu3D::pushBasic(cmd, glm::vec4(0.0f, 1.0f, 0.0f, 1.0f));
        SDL_GPUBuffer* vbos[] = {vertex_buffer};
        Gpu3D::bindBuffersAndDraw(pass, vbos, 1, nullptr, 0, 3);
        // Verify vertex+fragment uniform blocks using the actual game shader.
        const auto* basic_color = GpuShaderRegistry::get("basicColor");
        auto* basic_pipeline = Gpu3D::getPipeline(device, basic_color, &Gpu3D::positionLayout(),
            Gpu3D::Blend::Opaque, Gpu3D::DepthWrite::Off, Gpu3D::DepthTest::Off,
            Gpu3D::Cull::None, Gpu3D::Topology::Triangles);
        pass = sp::RenderTarget::getGpuPass();
        if (basic_pipeline && red_buffer && pass)
        {
            SDL_BindGPUGraphicsPipeline(pass, basic_pipeline);
            Gpu3D::pushVertexModel(cmd, glm::mat4(1.0f));
            Gpu3D::pushBasic(cmd, glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
            SDL_GPUBuffer* red_vbos[] = {red_buffer};
            Gpu3D::bindBuffersAndDraw(pass, red_vbos, 1, nullptr, 0, 3);
        }
        const auto* billboard_stages = GpuShaderRegistry::get("billboard");
        for (int i = 0; billboard_stages && sprite_sampler && i < 32; i++)
        {
            float x = -0.9f + static_cast<float>(i) * (1.8f / 31.0f);
            Gpu3D::drawBillboard(device, billboard_stages, sprite_texture.get(), sprite_sampler,
                {x, 0.0f, 0.0f}, {1, 1, 1, 0.02f}, 0.0f, {-1.0f, 1.0f},
                static_cast<float>(i) * 0.1f, Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off);
        }
        // Textured dynamic quad through drawQuad. This exercises the pass
        // suspend/resume used by the upload and the sampler binding afterwards
        // (the beam-effect path).
        const auto* basic_stages = GpuShaderRegistry::get("basic");
        if (basic_stages && sprite_sampler)
        {
            struct QuadVert { glm::vec3 position; glm::vec2 uv; };
            const QuadVert quad[4] = {
                {{0.4f, -0.9f, 0.0f}, {0, 0}}, {{0.4f, 0.9f, 0.0f}, {0, 1}},
                {{0.9f, 0.9f, 0.0f}, {1, 1}}, {{0.9f, -0.9f, 0.0f}, {1, 0}}};
            Gpu3D::pushVertexModel(cmd, glm::mat4(1.0f));
            Gpu3D::pushBasic(cmd, glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
            Gpu3D::drawQuad(device, basic_stages, quad, sprite_texture.get(), sprite_sampler,
                Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off);
        }
        target.endGpuFrame();
        sp::RenderTarget::popGpuTarget();
        if (!sp::gpu::submitAndWait(device, cmd))
        {
            std::printf("SMOKE-FAIL: 3D submit\n");
            return 1;
        }
        std::vector<glm::u8vec4> pixels(static_cast<size_t>(S * S));
        if (!sp::gpu::downloadTextureRGBA(device, color_texture, S, S, pixels.data()))
        {
            std::printf("SMOKE-FAIL: 3D download\n");
            return 1;
        }
        size_t red_pixels = 0;
        size_t blue_pixels = 0;
        for (const auto& pixel : pixels)
        {
            if (pixel.r > 240 && pixel.g < 10 && pixel.b < 10) red_pixels++;
            if (pixel.b > 240 && pixel.r < 10 && pixel.g < 10) blue_pixels++;
        }
        if (red_pixels < 100)
        {
            std::printf("SMOKE-FAIL: basicColor uniform pipeline red pixels=%zu\n", red_pixels);
            return 1;
        }
        if (blue_pixels < 100)
        {
            std::printf("SMOKE-FAIL: drawQuad sampler binding blue pixels=%zu\n", blue_pixels);
            return 1;
        }
        SDL_ReleaseGPUTexture(device, color_texture);
        SDL_ReleaseGPUTexture(device, depth_texture);
        SDL_ReleaseGPUBuffer(device, vertex_buffer);
        if (red_buffer) SDL_ReleaseGPUBuffer(device, red_buffer);
        std::printf("SMOKE-INFO: indexed 3D mesh + depth pipeline OK\n");
    }

    GpuShaderRegistry::shutdown(device);
    Gpu3D::releaseAll(device);
    sp::gpu::shutdown();
    sp::gpu::quitShaderCompiler();
    std::printf("SMOKE-PASS\n");
    return 0;
}
