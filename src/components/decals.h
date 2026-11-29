#pragma once

#include <vector>

#include <glm/vec2.hpp>

#include "io/dataBuffer.h"
#include "stringImproved.h"

// A decal projected onto a mesh in world space, anchored at a mesh UV
// coordinate. half_size is in world units; a value of 0 on either axis means
// the renderer should derive that axis automatically from the mesh.
struct Decal
{
    bool enabled = false;
    string texture;
    glm::vec2 center{0.5f, 0.5f};
    glm::vec2 half_size{0.0f, 0.0f};
    float rotation = 0.0f;
    float alpha = 1.0f;
};

class DecalComponent
{
public:
    std::vector<Decal> decals;
    bool decals_dirty = true;
};

// A texture layer drawn on the background skybox. face uses the API ordering:
// 0 = back, 1 = left, 2 = front, 3 = right, 4 = top, 5 = bottom.
struct BackgroundSkyboxLayer
{
    bool active = false;
    string texture;
    int face = 0;
    glm::vec2 center{0.5f, 0.5f};
    glm::vec2 half_size{0.5f, 0.5f};
    float alpha = 1.0f;

    bool operator==(const BackgroundSkyboxLayer& other) const
    {
        return active == other.active
            && texture == other.texture
            && face == other.face
            && center == other.center
            && half_size == other.half_size
            && alpha == other.alpha;
    }

    bool operator!=(const BackgroundSkyboxLayer& other) const
    {
        return !(*this == other);
    }
};

namespace sp::io
{
    inline DataBuffer& operator<<(DataBuffer& packet, const Decal& decal)
    {
        return packet
            << decal.enabled
            << decal.texture
            << decal.center.x << decal.center.y
            << decal.half_size.x << decal.half_size.y
            << decal.rotation
            << decal.alpha;
    }

    inline DataBuffer& operator>>(DataBuffer& packet, Decal& decal)
    {
        packet
            >> decal.enabled
            >> decal.texture
            >> decal.center.x >> decal.center.y
            >> decal.half_size.x >> decal.half_size.y
            >> decal.rotation
            >> decal.alpha;
        return packet;
    }

    inline DataBuffer& operator<<(DataBuffer& packet, const BackgroundSkyboxLayer& layer)
    {
        return packet
            << layer.active
            << layer.texture
            << layer.face
            << layer.center.x << layer.center.y
            << layer.half_size.x << layer.half_size.y
            << layer.alpha;
    }

    inline DataBuffer& operator>>(DataBuffer& packet, BackgroundSkyboxLayer& layer)
    {
        packet
            >> layer.active
            >> layer.texture
            >> layer.face
            >> layer.center.x >> layer.center.y
            >> layer.half_size.x >> layer.half_size.y
            >> layer.alpha;
        return packet;
    }
}
