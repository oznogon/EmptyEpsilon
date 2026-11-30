// Headless asteroid angle-sweep repro: renders a real asteroid mesh through the
// real objectShader:SPECULAR:NORMAL GPU pipeline at fine camera-angle steps and
// reports per-angle brightness. A lighting discontinuity (flicker) shows up as a
// large brightness jump between adjacent sub-degree steps.
// Usage: gpu_asteroid_sweep [packfile]   (default: EmptyEpsilon/packs/Asteroids.pack)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3_shadercross/SDL_shadercross.h>

#include <glm/glm.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtx/norm.hpp>

#include "graphics/gpuContext.h"
#include "graphics/gpuShader.h"
#include "graphics/gpuTexture.h"
#include "graphics/renderTarget.h"
#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include "shaderRegistry.h"
#include "mesh.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb/stb_image.h>
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace
{
struct PackFile
{
    std::string name;
    std::vector<uint8_t> bytes;
};

bool readPack(const char* path, std::vector<PackFile>& out)
{
    SDL_IOStream* f = SDL_IOFromFile(path, "rb");
    if (!f)
    {
        std::printf("SWEEP-FAIL: cannot open %s: %s\n", path, SDL_GetError());
        return false;
    }
    auto readBE32 = [&]() {
        uint8_t b[4];
        if (SDL_ReadIO(f, b, 4) != 4) return -1;
        return int((uint32_t(b[0]) << 24) | (uint32_t(b[1]) << 16) | (uint32_t(b[2]) << 8) | b[3]);
    };
    int version = readBE32();
    int count = readBE32();
    if (version != 0 || count < 0 || count > 100000)
    {
        std::printf("SWEEP-FAIL: bad pack header v=%d n=%d\n", version, count);
        SDL_CloseIO(f);
        return false;
    }
    struct Entry { std::string name; int pos; int size; };
    std::vector<Entry> entries;
    for (int i = 0; i < count; i++)
    {
        uint8_t len = 0;
        if (SDL_ReadIO(f, &len, 1) != 1) { SDL_CloseIO(f); return false; }
        std::string name(len, '\0');
        if (len && SDL_ReadIO(f, name.data(), len) != len) { SDL_CloseIO(f); return false; }
        int pos = readBE32(), size = readBE32();
        entries.push_back({name, pos, size});
    }
    for (auto& e : entries)
    {
        PackFile pf;
        pf.name = e.name;
        pf.bytes.resize(std::max(0, e.size));
        if (e.size > 0)
        {
            SDL_SeekIO(f, e.pos, SDL_IO_SEEK_SET);
            if (SDL_ReadIO(f, pf.bytes.data(), e.size) != (size_t)e.size)
            {
                std::printf("SWEEP-FAIL: short read %s\n", e.name.c_str());
                SDL_CloseIO(f);
                return false;
            }
        }
        out.push_back(std::move(pf));
    }
    SDL_CloseIO(f);
    return true;
}

const PackFile* findPack(const std::vector<PackFile>& pack, const std::string& suffix)
{
    for (auto& f : pack)
        if (f.name.size() >= suffix.size() && f.name.compare(f.name.size() - suffix.size(), suffix.size(), suffix) == 0)
            return &f;
    return nullptr;
}

// .model: big-endian int32 vertex count, then ModelDataVertex{pos3, normal3, uv2}
// as little-endian floats (mesh.cpp swaps only the count).
bool parseModel(const PackFile& file, std::vector<MeshVertex>& out)
{
    if (file.bytes.size() < 4) return false;
    const uint8_t* d = file.bytes.data();
    int n = int((uint32_t(d[0]) << 24) | (uint32_t(d[1]) << 16) | (uint32_t(d[2]) << 8) | d[3]);
    if (n <= 0 || 4 + size_t(n) * 32 != file.bytes.size()) return false;
    out.resize(n);
    for (int i = 0; i < n; i++)
    {
        float v[8];
        std::memcpy(v, d + 4 + i * 32, 32);
        // NOTE: host is little-endian like the file; matches mesh.cpp raw read.
        MeshVertex& m = out[i];
        for (int k = 0; k < 3; k++) { m.position[k] = v[k]; m.normal[k] = v[3 + k]; }
        m.uv[0] = v[6]; m.uv[1] = v[7];
        m.tangent[0] = m.tangent[1] = m.tangent[2] = 0.0f; m.tangent[3] = 1.0f;
    }
    // Tangent-frame computation, verbatim from Mesh::getMesh (mesh.cpp).
    for (size_t idx = 0; idx < out.size(); idx += 3)
    {
        auto p0 = glm::vec3(out[idx+0].position[0], out[idx+0].position[1], out[idx+0].position[2]);
        auto p1 = glm::vec3(out[idx+1].position[0], out[idx+1].position[1], out[idx+1].position[2]);
        auto p2 = glm::vec3(out[idx+2].position[0], out[idx+2].position[1], out[idx+2].position[2]);
        auto uv0 = glm::vec2(out[idx+0].uv[0], out[idx+0].uv[1]);
        auto uv1 = glm::vec2(out[idx+1].uv[0], out[idx+1].uv[1]);
        auto uv2 = glm::vec2(out[idx+2].uv[0], out[idx+2].uv[1]);
        glm::vec3 edge1 = p1 - p0;
        glm::vec3 edge2 = p2 - p0;
        glm::vec2 deltaUV1 = uv1 - uv0;
        glm::vec2 deltaUV2 = uv2 - uv0;
        auto normal = glm::vec3(out[idx].normal[0], out[idx].normal[1], out[idx].normal[2]);
        float determinant_sign = (deltaUV1.x * deltaUV2.y - deltaUV2.x * deltaUV1.y) < 0.0f ? -1.0f : 1.0f;
        auto tangent = determinant_sign * (deltaUV2.y * edge1 - deltaUV1.y * edge2);
        auto bitangent = determinant_sign * (deltaUV1.x * edge2 - deltaUV2.x * edge1);
        float handedness = glm::dot(glm::cross(normal, tangent), bitangent) < 0.0f ? -1.0f : 1.0f;
        if (glm::length2(tangent) <= 0.0f)
            tangent = glm::cross(normal, std::abs(normal.z) < 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f));
        for (int k = 0; k < 3; k++)
        {
            out[idx+k].tangent[0] = tangent.x;
            out[idx+k].tangent[1] = tangent.y;
            out[idx+k].tangent[2] = tangent.z;
            out[idx+k].tangent[3] = handedness;
        }
    }
    return true;
}

SDL_GPUTexture* uploadPng(SDL_GPUDevice* device, const PackFile& file, int& w, int& h)
{
    int comp = 0;
    uint8_t* px = stbi_load_from_memory(file.bytes.data(), (int)file.bytes.size(), &w, &h, &comp, 4);
    if (!px) return nullptr;
    SDL_GPUTexture* tex = sp::gpu::createTexture2D(device, w, h);
    if (tex && !sp::gpu::uploadTextureRGBA(device, tex, w, h, reinterpret_cast<const glm::u8vec4*>(px)))
    {
        sp::gpu::releaseTexture(device, tex);
        tex = nullptr;
    }
    stbi_image_free(px);
    return tex;
}

// View matrix construction, verbatim from GuiViewport3D::onDraw.
glm::mat4 buildView(const glm::vec3& cam, float yaw, float pitch, float roll)
{
    glm::mat4 view = glm::rotate(glm::identity<glm::mat4>(), glm::radians(90.0f), glm::vec3{1.0f, 0.0f, 0.0f});
    view = glm::scale(view, glm::vec3{1.0f, 1.0f, -1.0f});
    view = glm::rotate(view, glm::radians(-roll), glm::vec3{0.0f, 1.0f, 0.0f});
    view = glm::rotate(view, glm::radians(-pitch), glm::vec3{1.0f, 0.0f, 0.0f});
    view = glm::rotate(view, glm::radians(-(yaw + 90.0f)), glm::vec3{0.0f, 0.0f, 1.0f});
    view = glm::translate(view, -cam);
    return view;
}

} // namespace

int main(int argc, char** argv)
{
    const char* pack_path = argc > 1 ? argv[1] : "EmptyEpsilon/packs/Asteroids.pack";
    if (!sp::gpu::isEnabled())
    {
        std::printf("SWEEP-FAIL: GPU backend not enabled\n");
        return 1;
    }
    if (!SDL_Init(SDL_INIT_VIDEO) || !sp::gpu::initShaderCompiler())
    {
        std::printf("SWEEP-FAIL: SDL/GPU init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GPUDevice* device = sp::gpu::init(true);
    if (!device || !GpuShaderRegistry::compileAll(device))
    {
        std::printf("SWEEP-FAIL: device/shaders\n");
        return 1;
    }
    std::printf("SWEEP-INFO: driver %s\n", sp::gpu::backendName());

    std::vector<PackFile> pack;
    if (!readPack(pack_path, pack)) return 1;
    const PackFile* model_file = findPack(pack, "Astroid_1.model");
    const PackFile* tex_d = findPack(pack, "Astroid_1_d.png");
    const PackFile* tex_s = findPack(pack, "Astroid_1_s.png");
    const PackFile* tex_n = findPack(pack, "Astroid_1_n.png");
    if (!model_file || !tex_d || !tex_s || !tex_n)
    {
        std::printf("SWEEP-FAIL: asteroid assets missing\n");
        return 1;
    }
    std::vector<MeshVertex> verts;
    if (!parseModel(*model_file, verts))
    {
        std::printf("SWEEP-FAIL: model parse\n");
        return 1;
    }
    std::printf("SWEEP-INFO: mesh verts=%zu\n", verts.size());
    int dw, dh, sw, sh, nw, nh;
    SDL_GPUTexture* gpu_d = uploadPng(device, *tex_d, dw, dh);
    SDL_GPUTexture* gpu_s = uploadPng(device, *tex_s, sw, sh);
    SDL_GPUTexture* gpu_n = uploadPng(device, *tex_n, nw, nh);
    if (!gpu_d || !gpu_s || !gpu_n)
    {
        std::printf("SWEEP-FAIL: texture upload\n");
        return 1;
    }
    SDL_GPUSampler* sampler = sp::gpu::nearestClampSampler(device);
    SDL_GPUBuffer* vbo = Gpu3D::createStaticBuffer(device, verts.data(),
        (unsigned int)(verts.size() * sizeof(MeshVertex)), false);
    if (!vbo)
    {
        std::printf("SWEEP-FAIL: vbo\n");
        return 1;
    }
    const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("objectShader:SPECULAR:NORMAL");
    if (!stages)
    {
        std::printf("SWEEP-FAIL: missing SPECULAR:NORMAL variant\n");
        return 1;
    }

    const int S = 256;
    SDL_GPUTextureCreateInfo color_info{};
    color_info.type = SDL_GPU_TEXTURETYPE_2D;
    color_info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    color_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    color_info.width = S; color_info.height = S;
    color_info.layer_count_or_depth = 1; color_info.num_levels = 1;
    color_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture* color_tex = SDL_CreateGPUTexture(device, &color_info);
    SDL_GPUTextureCreateInfo depth_info{};
    depth_info.type = SDL_GPU_TEXTURETYPE_2D;
    depth_info.format = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
    depth_info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    depth_info.width = S; depth_info.height = S;
    depth_info.layer_count_or_depth = 1; depth_info.num_levels = 1;
    depth_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture* depth_tex = SDL_CreateGPUTexture(device, &depth_info);
    if (!color_tex || !depth_tex)
    {
        std::printf("SWEEP-FAIL: offscreen targets\n");
        return 1;
    }

    ShaderRegistry::setFog({0.0f, 0.0f, 0.0f}, 0.0f);
    const glm::vec3 rock{0.0f, 0.0f, 0.0f};
    const float rock_scale = 100.0f;
    const float cam_dist = 600.0f, cam_h = 150.0f;
    const float fov = 60.0f;
    glm::mat4 proj = glm::perspective(glm::radians(fov), 1.0f, 1.0f, 25000.0f);
    glm::mat4 model = glm::translate(glm::identity<glm::mat4>(), rock);
    model = glm::rotate(model, glm::radians(180.0f), glm::vec3{0.0f, 0.0f, 1.0f});
    model = glm::scale(model, glm::vec3{rock_scale});

    auto renderAngle = [&](float orbit_deg, float& out_mean, float& out_darkfrac, glm::vec3& out_L) {
        float a = glm::radians(orbit_deg);
        glm::vec3 cam{rock.x + cam_dist * std::cos(a), rock.y + cam_dist * std::sin(a), rock.z + cam_h};
        glm::vec2 d2{rock.x - cam.x, rock.y - cam.y};
        float yaw = glm::degrees(std::atan2(d2.y, d2.x));
        float pitch = glm::degrees(std::atan2(cam.z - rock.z, glm::length(d2)));
        glm::mat4 view = buildView(cam, yaw, pitch, 0.0f);
        ShaderRegistry::updateProjectionView(proj, view);

        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
        SDL_GPUColorTargetInfo color{};
        color.texture = color_tex;
        color.clear_color = {0, 0, 0, 0};
        color.load_op = SDL_GPU_LOADOP_CLEAR;
        color.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = depth_tex;
        depth.clear_depth = 1.0f;
        depth.load_op = SDL_GPU_LOADOP_CLEAR;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &color, 1, &depth);
        sp::RenderTarget target({float(S), float(S)}, {S, S});
        sp::RenderTarget::pushGpuTarget(color_tex, depth_tex, {S, S},
            SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREFORMAT_D16_UNORM);
        if (!target.beginGpuFrame(cmd, pass))
        {
            std::printf("SWEEP-FAIL: beginGpuFrame\n");
            return false;
        }
        SDL_GPUGraphicsPipeline* pipeline = Gpu3D::getPipeline(device, stages,
            &Gpu3D::meshLayout(), Gpu3D::Blend::Opaque, Gpu3D::DepthWrite::On,
            Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles);
        pass = sp::RenderTarget::getGpuPass();
        if (!pipeline || !pass)
        {
            std::printf("SWEEP-FAIL: pipeline\n");
            return false;
        }
        glm::vec3 tgt = model * glm::vec4{glm::vec3{0.0f}, 1.0f};
        glm::vec3 amb = Gpu3D::ambientDirection(tgt);
        glm::vec3 spec = Gpu3D::specularDirection(tgt);
        out_L = amb;
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        Gpu3D::pushVertexModel(cmd, model);
        Gpu3D::pushObject(cmd, amb, spec, 0.0f, glm::vec4{1.0f, 1.0f, 1.0f, 1.0f});
        SDL_GPUTextureSamplerBinding bindings[4] = {
            {gpu_d, sampler}, {gpu_s, sampler}, {gpu_d, sampler}, {gpu_n, sampler}};
        SDL_BindGPUFragmentSamplers(pass, 0, bindings, 4);
        SDL_GPUBuffer* vbos[] = {vbo};
        Gpu3D::bindBuffersAndDraw(pass, vbos, 1, nullptr, 0, (unsigned int)verts.size());
        target.endGpuFrame();
        sp::RenderTarget::popGpuTarget();
        if (!sp::gpu::submitAndWait(device, cmd))
        {
            std::printf("SWEEP-FAIL: submit\n");
            return false;
        }
        std::vector<glm::u8vec4> pixels(size_t(S) * S);
        if (!sp::gpu::downloadTextureRGBA(device, color_tex, S, S, pixels.data()))
        {
            std::printf("SWEEP-FAIL: download\n");
            return false;
        }
        double sum = 0.0;
        size_t rock_px = 0, dark_px = 0;
        for (auto& p : pixels)
        {
            if (p.a > 128)
            {
                rock_px++;
                double lum = (0.2126 * p.r + 0.7152 * p.g + 0.0722 * p.b) / 255.0;
                sum += lum;
                if (lum < 0.08) dark_px++;
            }
        }
        out_mean = rock_px ? float(sum / rock_px) : -1.0f;
        out_darkfrac = rock_px ? float(dark_px) / float(rock_px) : -1.0f;
        return true;
    };

    std::printf("SWEEP-INFO: coarse orbit sweep (rock at origin, cam dist %.0f h %.0f):\n",
        static_cast<double>(cam_dist), static_cast<double>(cam_h));
    std::printf("SWEEP-INFO: deg | mean_lum | dark_frac | light_dir\n");
    float darkest = 1e9, darkest_deg = 0;
    float prev_mean = -1;
    float max_jump = 0, max_jump_deg = 0;
    for (float deg = 0.0f; deg < 360.0f; deg += 5.0f)
    {
        float mean, darkfrac;
        glm::vec3 L;
        if (!renderAngle(deg, mean, darkfrac, L)) return 1;
        if (prev_mean >= 0)
        {
            float jump = std::abs(mean - prev_mean);
            if (jump > max_jump) { max_jump = jump; max_jump_deg = deg; }
        }
        prev_mean = mean;
        if (mean < darkest) { darkest = mean; darkest_deg = deg; }
        std::printf("SWEEP-INFO: %6.1f | %8.4f | %9.4f | (%.3f,%.3f,%.3f)\n",
            static_cast<double>(deg), static_cast<double>(mean), static_cast<double>(darkfrac),
            static_cast<double>(L.x), static_cast<double>(L.y), static_cast<double>(L.z));
    }
    std::printf("SWEEP-INFO: coarse max adjacent(5deg) jump=%f at %.1f, darkest=%.4f at %.1f\n",
        static_cast<double>(max_jump), static_cast<double>(max_jump_deg),
        static_cast<double>(darkest), static_cast<double>(darkest_deg));
    std::printf("SWEEP-INFO: fine sweep +-2deg step 0.1 around %.1f:\n", static_cast<double>(darkest_deg));
    prev_mean = -1;
    max_jump = 0; max_jump_deg = 0;
    for (float d = -2.0f; d <= 2.001f; d += 0.1f)
    {
        float deg = darkest_deg + d;
        float mean, darkfrac;
        glm::vec3 L;
        if (!renderAngle(deg, mean, darkfrac, L)) return 1;
        if (prev_mean >= 0)
        {
            float jump = std::abs(mean - prev_mean);
            if (jump > max_jump) { max_jump = jump; max_jump_deg = deg; }
        }
        prev_mean = mean;
        std::printf("SWEEP-INFO: %8.3f | %8.4f | %9.4f | (%.4f,%.4f,%.4f)\n",
            static_cast<double>(deg), static_cast<double>(mean), static_cast<double>(darkfrac),
            static_cast<double>(L.x), static_cast<double>(L.y), static_cast<double>(L.z));
    }
    std::printf("SWEEP-INFO: fine max adjacent(0.1deg) jump=%f at %.3f\n",
        static_cast<double>(max_jump), static_cast<double>(max_jump_deg));
    std::printf("SWEEP-DONE\n");
    return 0;
}
