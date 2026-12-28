function defaultBlackHoleSingularity(self, entity)
    -- Try to destroy the object by inflicting a huge amount of damage
    entity:takeDamage(100000.0, "kinetic")

    -- Destroy the object if it doesn't have a hull
    if entity.components.hull == nil or entity.components.hull.allow_destruction or entity:isPrefab("Planet") then
        entity:destroy()
    end
end

local blackHolePrefab = Prefab("BlackHole", SpaceObjectPrefab, {
    components = {
        never_radar_blocked = {},
        gravity = {
            range = 5000,
            damage = true,
            on_singularity = defaultBlackHoleSingularity,
        },
        avoid_object = { range = 7000 },
        radar_signature = { gravitational = 0.9 },
        radar_trace = {
            icon = "radar/blackHole.png",
            min_size = 0,
            max_size = 2048,
            radius = 5000,
        },
        billboard_render = {
            texture = "blackHole3d.png",
            size = 5000,
            face_camera = false,
        },
        singularity_render = {
            type = "blackhole",
            radius = 5000,
            lensing_strength = 0.33,
            ring_inner_scale = 1.15,
            ring_outer_scale = 2.50,
            brightness = 0.50,
            glow_strength = 3.00,
        },
    },
})

--- A BlackHole is a piece of space terrain that pulls all nearby entities within a 5U radius, including otherwise immobile entities like stations, toward its center.
--- An entity capable of taking damage is dealt an increasing amount of damage as it approaches the BlackHole's center.
--- Upon reaching the center, any entity is instantly destroyed even if it's otherwise incapable of taking damage.
--- AI behaviors avoid BlackHoles by a 2U margin.
--- With the optional shader-based singularity renderer enabled, a BlackHole renders as a gravitationally lensed event horizon with an accretion disk. Otherwise its billboard texture is used.
--- In 3D space, a BlackHole resembles a black sphere with blue horizon.
--- Example: black_hole = BlackHole():setPosition(1000,2000)
--- @type creation
function BlackHole()
    return blackHolePrefab:spawn()
end
