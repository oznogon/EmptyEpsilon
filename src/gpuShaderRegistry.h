#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace sp {
namespace gpu {
struct ShaderStages;
}
}

typedef struct SDL_GPUDevice SDL_GPUDevice;

// GpuShaderRegistry manages the compiled SDL_GPUShader pairs for every shader.
// Core shaders are built from build-time embedded SPIR-V blobs in the resource
// provider (resources/shaders/gpu/*.shader). Cosmetic post-processing shaders
// are registered at runtime from precompiled SPIR-V pairs in the resource
// provider. Mirrors ShaderRegistry::Shaders naming ("name" / "name:DEFINE...").
namespace GpuShaderRegistry
{
    // Compile every shader pair for the device, log failures.
    bool compileAll(SDL_GPUDevice* device);
    // Register a runtime-discovered shader pair (cosmetic post-processors).
    // Returns false for an empty/duplicate/invalid entry.
    bool addDynamic(std::string_view name,
        const uint32_t* vert, size_t vert_words,
        const uint32_t* frag, size_t frag_words);
    // Look up a compiled pair ("basic", "objectShader:ILLUMINATION:SPECULAR",
    // "batch_textured", "cosmetic_00_grayscale", ...). Returns nullptr if
    // missing/not compiled.
    const sp::gpu::ShaderStages* get(std::string_view name);
    // Release everything. Safe to call when nothing is compiled.
    void shutdown(SDL_GPUDevice* device);
    // Count known shader variants.
    unsigned int count();
}
