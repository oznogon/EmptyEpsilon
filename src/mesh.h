#pragma once

#include "nonCopyable.h"
#include "stringImproved.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

struct SDL_GPUBuffer;
struct SDL_GPURenderPass;
struct SDL_GPUDevice;

struct MeshVertex
{
    float position[3];
    float normal[3];
    float uv[2];
    // xyz: tangent. w: bitangent handedness, +1 or -1.
    float tangent[4];
};

struct MeshSurfacePoint
{
    bool valid = false;
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
    glm::vec3 tangent{1.0f, 0.0f, 0.0f};
    glm::vec3 bitangent{0.0f, 1.0f, 0.0f};
};

class Mesh : sp::NonCopyable
{
    std::vector<MeshVertex> vertices;
    std::vector<uint16_t> indices;
    uint32_t face_count{};
    mutable std::unordered_map<uint64_t, MeshSurfacePoint> surface_point_cache;
    // GPU mirrors, uploaded at construction when the shared device is up.
    SDL_GPUBuffer* gpu_vertex_buffer = nullptr;
    SDL_GPUBuffer* gpu_index_buffer = nullptr;
public:
    float greatest_distance_from_center{};
    explicit Mesh(std::vector<MeshVertex>&& vertices);
    ~Mesh();
    // Bind buffers and draw (pipeline bound by the caller).
    void renderGpu(SDL_GPURenderPass* pass);

    glm::vec3 randomPoint();

    // Find the surface point whose UV triangle contains the given coordinate.
    MeshSurfacePoint getSurfacePointAtUV(glm::vec2 uv) const;

    // Calculate the center all vertices in this mesh, and return the distance
    // of the point farthest from that center.
    float greatestDistanceFromCenter(std::vector<MeshVertex>& vertices);

    static Mesh* getMesh(const string& filename);
};
