#pragma once

// GPU shader registry (Phase 2 of the OpenGL -> SDL3 GPU migration).
// Owns the compiled SDL_GPUShader pairs for every game shader, built from the
// build-time embedded SPIRV blobs (resources/shaders/gpu/*.shader -> glslang).
// Mirrors ShaderRegistry::Shaders naming ("name" / "name:DEFINE...").

#include <string_view>

namespace sp {
namespace gpu {
struct ShaderStages;
}
}

typedef struct SDL_GPUDevice SDL_GPUDevice;

namespace GpuShaderRegistry
{
    // Compile every known shader pair for the device. Idempotent; returns false
    // on the first failure (check the log for the shader name).
    bool compileAll(SDL_GPUDevice* device);
    // Look up a compiled pair ("basic", "objectShader:ILLUMINATION:SPECULAR",
    // "batch_textured", ...). Returns nullptr if missing/not compiled.
    const sp::gpu::ShaderStages* get(std::string_view name);
    // Release everything. Safe to call when nothing is compiled.
    void shutdown(SDL_GPUDevice* device);
    // Number of known shader variants (compiled or not).
    unsigned int count();
}
