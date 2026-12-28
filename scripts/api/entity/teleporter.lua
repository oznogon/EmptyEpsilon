-- By default, on_teleportation teleports the given entity to the given target coordinates, but only if the coordinates exist and aren't { 0, 0 }.
local function defaultOnTeleportation(target_coordinates, entity)
    if entity == nil or not entity:isValid() then
        return
    end
    if target_coordinates == nil then
        return
    end
    if target_coordinates[1] == 0 and target_coordinates[2] == 0 then
        return
    end

    entity:setPosition(target_coordinates[1], target_coordinates[2])
end

local function defaultWormHoleOnSingularity(self, entity)
    self:teleport(entity)
end

local wormhole_radius = 2500
local wormHolePrefab = Prefab("WormHole", SpaceObjectPrefab, {
    components = {
        never_radar_blocked = {},
        gravity = {
            range = wormhole_radius,
            damage = false,
            on_singularity = defaultWormHoleOnSingularity,
        },
        teleporter = {
            on_teleportation = defaultOnTeleportation,
            teleport_on_collision = false,
        },
        avoid_object = { range = wormhole_radius * 1.2 },
        radar_signature = { gravitational = 0.9 },
        radar_trace = {
            icon = "radar/wormHole.png",
            min_size = 0,
            max_size = 2048,
            radius = wormhole_radius,
        },
        billboard_render = {
            texture = "wormHole3d.png",
            size = wormhole_radius * 2,
        },
        singularity_render = {
            type = "wormhole",
            radius = wormhole_radius,
            lensing_strength = 0.15,
        },
    },
})

--- A WormHole is a piece of space terrain that pulls all nearby entities within a 2.5U radius, including otherwise immobile entities like stations, toward its center.
--- Any entity that reaches its center is teleported to another point in space by its Teleporter component.
--- With the optional shader-based singularity renderer enabled, a WormHole renders as a gravitationally lensed portal. Otherwise its billboard texture is used.
--- AI behaviors avoid WormHoles by a 0.5U margin.
--- Example: wormhole = WormHole():setPosition(1000,1000):setTargetPosition(10000,10000)
--- @type creation
function WormHole()
    return wormHolePrefab:spawn()
end

local Entity = getLuaEntityFunctionTable()

--- Sets this Teleporter's destination coordinates.
--- Example: teleporter:setTeleporterTarget(10000,10000)
function Entity:setTeleporterTarget(x, y)
    if self.components.teleporter then
        self.components.teleporter.target_coordinates = { x, y }
    end
    return self
end
--- [DEPRECATED]
--- Replaced by Entity:setTeleporterTarget(x, y)
function Entity:setTargetPosition(x, y)
    return self:setTeleporterTarget(x, y)
end

--- Returns this Teleporter's destination coordinates.
--- Example: x,y = teleporter:getTeleporterTarget()
function Entity:getTeleporterTarget()
    local teleporter = self.components.teleporter
    if teleporter and teleporter.target_coordinates then
        return teleporter.target_coordinates[1], teleporter.target_coordinates[2]
    end
    return nil
end
--- [DEPRECATED]
--- Replaced by Entity:getTeleporterTarget()
function Entity:getTargetPosition()
    return self:getTeleporterTarget()
end

--- Sets whether this Teleporter triggers when another entity collides with it.
--- The Teleporter must have a Physics component for collision triggering.
--- If this entity also has a Zone component, this controls whether entering the zone triggers.
--- Example: teleporter:setTeleportOnCollision(false)
function Entity:setTeleportOnCollision(enabled)
    if self.components.teleporter then
        self.components.teleporter.teleport_on_collision = enabled
    end
    return self
end

--- Sets this Teleporter's on_teleportation callback.
--- The callback receives target_coordinates and the entity to teleport.
--- Example: teleporter:setOnTeleportation(function(target, entity) entity:setPosition(target[1], target[2]) end)
function Entity:setOnTeleportation(callback)
    if self.components.teleporter then
        self.components.teleporter.on_teleportation = callback
    end
    return self
end
--- [DEPRECATED]
--- Prefer Entity:setOnTeleportation()
--- Overrides on_teleportation to replicate legacy wormhole onTeleportation() callback behavior.
--- Defines a function to call after this WormHole teleports an entity.
--- Passes the WormHole object and the teleported entity.
--- Example:
--- -- Outputs teleportation details to the console window and logging file
--- wormhole:onTeleportation(function(this_wormhole,teleported_object) print(teleported_object:getCallSign() .. " teleported to " .. this_wormhole:getTargetPosition()) end)
function Entity:onTeleportation(callback)
    if self.components.teleporter then
        self.components.teleporter.on_teleportation = function(target_coordinates, teleported_object)
            defaultOnTeleportation(target_coordinates, teleported_object)
            if callback then
                callback(self, teleported_object)
            end
        end
    end
    return self
end

--- Triggers this Teleporter's on_teleportation callback for the given entity, or falls back to the default if none is defined.
--- Example: teleporter:teleport(ship)
function Entity:teleport(entity)
    local teleporter = self.components.teleporter
    if teleporter == nil then
        return self
    end

    local target_coordinates = teleporter.target_coordinates

    if teleporter.on_teleportation == nil then
        teleporter.on_teleportation(target_coordinates, entity)
    else
        defaultOnTeleportation(target_coordinates, entity)
    end

    return self
end
