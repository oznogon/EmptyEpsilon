#pragma once

// Runtime discovery of cosmetic post-processing shaders.
//
// EmptyEpsilon discovers cosmetic shaders through the resource provider as
// precompiled SPIR-V pairs, such as:
//
// resources/shaders/cosmetic/<name>.vert.spv
// resources/shaders/cosmetic/<name>.frag.spv

#include <cstdint>
#include <string>
#include <vector>

struct CosmeticShaderBlob
{
    std::string name;
    std::vector<uint32_t> vert;
    std::vector<uint32_t> frag;
};

namespace CosmeticShaders
{
    // Discover "<name>.vert.spv" + "<name>.frag.spv" pairs.
    std::vector<CosmeticShaderBlob> discover();
}
