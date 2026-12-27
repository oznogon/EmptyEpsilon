#include "multiplayer/rendering.h"
#include "multiplayer.h"

namespace sp::io {
    static inline DataBuffer& operator << (DataBuffer& packet, const EngineEmitter::Emitter& e) { return packet << e.position << e.color << e.scale; } \
    static inline DataBuffer& operator >> (DataBuffer& packet, EngineEmitter::Emitter& e) { packet >> e.position >> e.color >> e.scale; return packet; }
    static inline DataBuffer& operator << (DataBuffer& packet, const NebulaRenderer::Cloud& c) { return packet << c.offset << c.offset_z << c.texture.name << c.size; } \
    static inline DataBuffer& operator >> (DataBuffer& packet, NebulaRenderer::Cloud& c) { packet >> c.offset >> c.offset_z >> c.texture.name >> c.size; return packet; }
}

BASIC_REPLICATION_IMPL(MeshRenderComponentReplication, MeshRenderComponent)
    BASIC_REPLICATION_FIELD(mesh.name);
    BASIC_REPLICATION_FIELD(texture.name);
    BASIC_REPLICATION_FIELD(specular_texture.name);
    BASIC_REPLICATION_FIELD(illumination_texture.name);
    BASIC_REPLICATION_FIELD(normal_texture.name);
    BASIC_REPLICATION_FIELD(mesh_offset);
    BASIC_REPLICATION_FIELD(scale);
}
BASIC_REPLICATION_IMPL(DecalComponentReplication, DecalComponent)
    REPLICATE_VECTOR_IF_DIRTY(decals, decals_dirty);
}

BASIC_REPLICATION_IMPL(EngineEmitterReplication, EngineEmitter)
    REPLICATE_VECTOR_IF_DIRTY(emitters, emitters_dirty);
}
BASIC_REPLICATION_IMPL(NebulaRendererReplication, NebulaRenderer)
    BASIC_REPLICATION_FIELD(render_range);
    BASIC_REPLICATION_FIELD(radius);
    BASIC_REPLICATION_FIELD(fog_transition_distance);
    BASIC_REPLICATION_FIELD(fog_color);
    BASIC_REPLICATION_FIELD(cloud_density);
    BASIC_REPLICATION_FIELD(visibility_distance);
    BASIC_REPLICATION_FIELD(seed);
    BASIC_REPLICATION_FIELD(volumetric);
    BASIC_REPLICATION_FIELD(volumetric_height);
    REPLICATE_VECTOR_IF_DIRTY(clouds, clouds_dirty);
}
BASIC_REPLICATION_IMPL(ExplosionEffectReplication, ExplosionEffect)
    BASIC_REPLICATION_FIELD(size);
    BASIC_REPLICATION_FIELD(radar);
    BASIC_REPLICATION_FIELD(electrical);
}
BASIC_REPLICATION_IMPL(PlanetRenderReplication, PlanetRender)
    BASIC_REPLICATION_FIELD(size);
    BASIC_REPLICATION_FIELD(cloud_size);
    BASIC_REPLICATION_FIELD(atmosphere_size);
    BASIC_REPLICATION_FIELD(texture);
    BASIC_REPLICATION_FIELD(cloud_texture);
    BASIC_REPLICATION_FIELD(atmosphere_texture);
    BASIC_REPLICATION_FIELD(atmosphere_color);
    BASIC_REPLICATION_FIELD(distance_from_movement_plane);
    BASIC_REPLICATION_FIELD(ring);
    BASIC_REPLICATION_FIELD(ring_color);
    BASIC_REPLICATION_FIELD(ring_relative_radius);
    BASIC_REPLICATION_FIELD(ring_width);
    BASIC_REPLICATION_FIELD(ring_band_frequency);
    BASIC_REPLICATION_FIELD(ring_band_contrast);
    BASIC_REPLICATION_FIELD(ring_gaps);
    BASIC_REPLICATION_FIELD(ring_opacity);
}
BASIC_REPLICATION_IMPL(BillboardRendererReplication, BillboardRenderer)
    BASIC_REPLICATION_FIELD(size);
    BASIC_REPLICATION_FIELD(texture);
    BASIC_REPLICATION_FIELD(face_camera);
}
BASIC_REPLICATION_IMPL(SingularityRendererReplication, SingularityRenderer)
    BASIC_REPLICATION_FIELD(type);
    BASIC_REPLICATION_FIELD(radius);
    BASIC_REPLICATION_FIELD(ring_inner_scale);
    BASIC_REPLICATION_FIELD(ring_outer_scale);
    BASIC_REPLICATION_FIELD(lensing_strength);
    BASIC_REPLICATION_FIELD(brightness);
    BASIC_REPLICATION_FIELD(glow_strength);
    BASIC_REPLICATION_FIELD(spin_speed);
}
