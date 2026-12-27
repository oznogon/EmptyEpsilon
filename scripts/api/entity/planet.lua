local planetPrefab = Prefab("Planet", SpaceObjectPrefab, {
    components = {
        radar_signature = { gravitational = 0.5, thermal = 0.3 },
        planet_render = {
            size = 5000,
            cloud_size = 5200,
        },
        physics = { type = "static", size = 5000 },
        avoid_object = { range = 6000 },
        never_radar_blocked = {},
        hull = {
            allow_destruction = false,
            targetable = false,
            current = 1,
            max = 1,
        },
    },
    generate = function(ctx)
        return { transform = { rotation = random(0, 360) } }
    end,
})

--- A Planet is a spherical piece of space terrain that can orbit other entities.
--- Each Planet has separate textures for its surface, atmosphere, and cloud layers.
--- Several planetary textures are included in the resources/planets/ directory.
--- Planets can collide with objects and run callback functions upon collisions.
--- Examples:
--- -- Creates a small planetary system with a sun, a planet orbiting the sun, and a moon orbiting the planet.
--- sun = Planet():setPosition(5000, 15000):setPlanetRadius(1000):setPlanetAtmosphereTexture("planets/star-1.png"):setPlanetAtmosphereColor(1.0, 1.0, 1.0)
--- planet = Planet():setPosition(5000, 5000):setPlanetRadius(3000):setPlanetSurfaceTexture("planets/planet-1.png")
--- planet:setPlanetCloudTexture("planets/clouds-1.png"):setPlanetAtmosphereTexture("planets/atmosphere.png"):setPlanetAtmosphereColor(0.2, 0.2, 1.0):setOrbit(sun,40)
--- planet:onCollision(function(self, collider) collider:takeDamage(5, "kinetic", self:getPosition()) end)
--- moon = Planet():setPosition(5000, 0):setPlanetRadius(1000):setPlanetSurfaceTexture("planets/moon-1.png"):setAxialRotationTime(20.0):setOrbit(planet,20)
--- @type creation
function Planet()
    return planetPrefab:spawn()
end

local Entity = getLuaEntityFunctionTable()
--- Sets this Planet's atmospheric effect color.
--- Example: planet:setPlanetAtmosphereColor(0.2,0.2,1.0) -- sets a blue atmosphere
function Entity:setPlanetAtmosphereColor(r, g, b)
    if self.components.planet_render then
        self.components.planet_render.atmosphere_color = { r, g, b }
    end
    return self
end
--- Sets this Planet's atmospheric effect texture.
--- Valid values are filenames of PNG files relative to the resources/ directory.
--- Optional; if defined, atmosphere textures should be transparent or translucent.
--- For stars, you can set an atmosphere texture such as planets/star-1.png with no surface texture.
--- Example: planet:setPlanetAtmosphereTexture("planets/atmosphere.png")
function Entity:setPlanetAtmosphereTexture(texture)
    if self.components.planet_render then
        self.components.planet_render.atmosphere_texture = texture
    end
    return self
end
--- Sets this Planet's surface texture.
--- Valid values are filenames of PNG files relative to the resources/ directory.
--- Optional; if defined, surface textures should be opaque and use a 2:1-ratio equirectangular projection.
--- Example: planet:setPlanetSurfaceTexture("planets/planet-1.png")
function Entity:setPlanetSurfaceTexture(texture)
    if self.components.planet_render then
        self.components.planet_render.texture = texture
    end
    return self
end
--- Sets this Planet's cloud layer effect texture, which rotates independently of the planet.
--- Valid values are filenames of PNG files relative to the resources/ directory.
--- Optional; if defined, cloud layer textures should be transparent or translucent.
--- Example: planet:setPlanetCloudTexture("planets/cloud-1.png")
function Entity:setPlanetCloudTexture(texture)
    if self.components.planet_render then
        self.components.planet_render.cloud_texture = texture
    end
    return self
end
--- Returns this Planet's radius.
--- Example: planet:getPlanetRadius()
function Entity:getPlanetRadius()
    if self.components.planet_render then
        return self.components.planet_render.size
    end
    return 1000.0
end
--- Updates this Planet's collision and AI avoidance radii based on its size
--- and distance from the movement plane. A planet entirely outside the
--- movement plane has no collision or avoidance radius.
--- Example: planet:updatePlanetCollision()
function Entity:updatePlanetCollision()
    local pr = self.components.planet_render
    if not pr then
        return self
    end

    if (pr.size * pr.size)
        > (pr.distance_from_movement_plane * pr.distance_from_movement_plane)
    then
        local collision_size = math.sqrt(
            (pr.size * pr.size)
                - (
                    pr.distance_from_movement_plane
                    * pr.distance_from_movement_plane
                )
        ) * 1.2
        self.components.physics = {
            type = "static",
            size = collision_size
        }
        self.components.avoid_object = { range = collision_size }
    else
        self.components.physics = nil
        self.components.avoid_object = nil
    end

    return self
end
--- Sets this Planet's radius, which also sets:
--- - its cloud radius to 1.05x this value
--- - its atmosphere radius to 1.2x this value
--- - its collision size to a function of this value and the planet's z-position
--- Defaults to 5000 (5U).
--- Example: planet:setPlanetRadius(2000)
function Entity:setPlanetRadius(size)
    local pr = self.components.planet_render
    if pr then
        pr.size = size
        pr.cloud_size = size * 1.05
        pr.atmosphere_size = size * 1.2
        self:updatePlanetCollision()
    end
    return self
end
--- Returns this Planet's collision radius.
--- Defaults to a function of the Planet's radius and its z-position.
--- AI behaviors use this size to plot routes that try to avoid colliding with this Planet.
--- Example: planet:getCollisionSize()
function Entity:getCollisionSize()
    if self.components.physics then
        return self.components.physics.size
    end
    return 0.0
end
--- Sets this Planet's cloud radius, overriding Planet:setPlanetRadius().
--- Defaults to 1.05x this Planet's radius.
--- If this value isn't larger than the Planet's radius, the cloud layer won't be visible.
--- Example: planet:setPlanetCloudRadius(2500) -- sets this Planet's cloud radius to 2.5U
function Entity:setPlanetCloudRadius(radius)
    if self.components.planet_render then
        self.components.planet_render.cloud_size = radius
    end
    return self
end
--- Sets the z-position of this Planet, the distance by which it's offset above (positive) or below (negative) the movement plane.
--- This value also modifies the Planet's collision radius.
--- Defaults to 0.
--- Example: planet:setDistanceFromMovementPlane(-500) -- sets the planet 0.5U below the movement plane
function Entity:setDistanceFromMovementPlane(z)
    local pr = self.components.planet_render
    if pr then
        pr.distance_from_movement_plane = z
        self:updatePlanetCollision()
    end
    return self
end
--- Enables or disables this Planet's planetary ring.
--- Example: planet:setPlanetRingEnabled(true)
function Entity:setPlanetRingEnabled(enabled)
    if self.components.planet_render then
        self.components.planet_render.ring = enabled and true or false
    end
    return self
end
--- Sets this Planet's planetary ring color.
--- Example: planet:setPlanetRingColor(0.7, 0.54, 0.32)
function Entity:setPlanetRingColor(r, g, b)
    if self.components.planet_render then
        self.components.planet_render.ring_color = { r, g, b }
    end
    return self
end
--- Sets this Planet's ring inner radius as a multiple of the planet's radius.
--- Example: planet:setPlanetRingRelativeRadius(1.5)
function Entity:setPlanetRingRelativeRadius(radius)
    if self.components.planet_render then
        self.components.planet_render.ring_relative_radius = radius
    end
    return self
end
--- Sets this Planet's ring width in world units.
--- Example: planet:setPlanetRingWidth(1000)
function Entity:setPlanetRingWidth(width)
    if self.components.planet_render then
        self.components.planet_render.ring_width = width
    end
    return self
end
--- Sets this Planet's ring band frequency, clamped to 0-1.
--- Example: planet:setPlanetRingBandFrequency(0.4)
function Entity:setPlanetRingBandFrequency(frequency)
    if self.components.planet_render then
        self.components.planet_render.ring_band_frequency = frequency
    end
    return self
end
--- Sets this Planet's ring band contrast, clamped to 0-1.
--- Example: planet:setPlanetRingBandContrast(0.65)
function Entity:setPlanetRingBandContrast(contrast)
    if self.components.planet_render then
        self.components.planet_render.ring_band_contrast = contrast
    end
    return self
end
--- Sets this Planet's ring gap amount, clamped to 0-1.
--- Example: planet:setPlanetRingGaps(0.5)
function Entity:setPlanetRingGaps(gaps)
    if self.components.planet_render then
        self.components.planet_render.ring_gaps = gaps
    end
    return self
end
--- Sets this Planet's ring opacity, clamped to 0-1.
--- Example: planet:setPlanetRingOpacity(0.85)
function Entity:setPlanetRingOpacity(opacity)
    if self.components.planet_render then
        self.components.planet_render.ring_opacity = opacity
    end
    return self
end
--- Sets this entity's axial rotation time, in seconds per full rotation.
--- This uses the Spin component.
--- Defaults to 0.
--- Example: entity:setAxialRotationTime(20)
function Entity:setAxialRotationTime(rotation_time)
    if rotation_time ~= 0.0 then
        self.components.spin = { rate = 360.0 / rotation_time }
    else
        self.components.spin = nil
    end
    return self
end
--- Sets an entity around which this entity orbits, as well as its orbital period in seconds. Setting time to 0 will stop movement, while still being locked in orbit.
--- An orbit can be cancelled by setting the target to nil.
--- Example:
--- moon:setOrbit(planet, 20)
--- moon:setOrbit(nil) -- undo orbiting
function Entity:setOrbit(target, time)
    if target == nil then
        self.components.orbit = nil
        return self
    end
    local x0, y0 = self:getPosition()
    local x1, y1 = target:getPosition()
    local xd, yd = (x1 - x0), (y1 - y0)
    local distance = math.sqrt(xd * xd + yd * yd)
    self.components.orbit = {
        target = target,
        center = { x1, y1 },
        distance = distance,
        time = time,
    }
    return self
end
