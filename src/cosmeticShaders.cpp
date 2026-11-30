#include "cosmeticShaders.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <string_view>
#include <utility>

#include "logging.h"
#include "resources.h"

namespace
{
    constexpr uint32_t kSpirvMagic = 0x07230203;
    constexpr std::string_view kFragmentSuffix = ".frag.spv";

    bool readSpirv(const std::string& path, std::vector<uint32_t>& out)
    {
        P<ResourceStream> stream = getResourceStream(path);
        if (!stream)
        {
            LOG(Warning, "[cosmetic] Missing shader stage: ", path);
            return false;
        }

        const size_t size = stream->getSize();
        if (size == 0 || (size % sizeof(uint32_t)) != 0)
        {
            LOG(Warning, "[cosmetic] Ignoring ", path, ": invalid SPIR-V size ", size);
            return false;
        }

        std::string bytes;
        bytes.resize(size);
        if (stream->read(bytes.data(), size) != size)
        {
            LOG(Warning, "[cosmetic] Failed to read ", path);
            return false;
        }

        out.resize(size / sizeof(uint32_t));
        std::memcpy(out.data(), bytes.data(), size);
        if (out.empty() || out.front() != kSpirvMagic)
        {
            LOG(Warning, "[cosmetic] Ignoring ", path, ": not a SPIR-V module");
            out.clear();
            return false;
        }
        return true;
    }
}

std::vector<CosmeticShaderBlob> CosmeticShaders::discover()
{
    std::vector<CosmeticShaderBlob> result;
    std::set<std::string> seen;

    for (const auto& fragment_resource : findResources("shaders/cosmetic/*.frag.spv"))
    {
        const std::string fragment_path = fragment_resource;
        if (fragment_path.size() <= kFragmentSuffix.size()
            || fragment_path.compare(fragment_path.size() - kFragmentSuffix.size(),
                kFragmentSuffix.size(), kFragmentSuffix) != 0)
            continue;

        const size_t slash = fragment_path.rfind('/');
        if (slash == std::string::npos)
            continue;

        const std::string directory = fragment_path.substr(0, slash + 1);
        std::string name = fragment_path.substr(slash + 1);
        name.resize(name.size() - kFragmentSuffix.size());
        if (name.empty() || !seen.insert(name).second)
            continue;

        CosmeticShaderBlob blob;
        blob.name = name;
        if (!readSpirv(directory + name + ".vert.spv", blob.vert))
            continue;
        if (!readSpirv(fragment_path, blob.frag))
            continue;
        result.push_back(std::move(blob));
    }

    std::sort(result.begin(), result.end(),
        [](const CosmeticShaderBlob& a, const CosmeticShaderBlob& b) {
            return a.name < b.name;
        });
    return result;
}
