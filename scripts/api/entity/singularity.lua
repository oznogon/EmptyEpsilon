local Entity = getLuaEntityFunctionTable()

--- Sets this entity's SingularityRenderer type.
--- Valid values are "blackhole" and "wormhole".
--- Does nothing if this entity has no SingularityRenderer component.
--- Example: worm_hole:setSingularityType("wormhole")
function Entity:setSingularityType(singularity_type)
    local sr = self.components.singularity_render
    if sr then sr.type = singularity_type end
    return self
end

--- Returns this entity's SingularityRenderer type, or nil if it has no SingularityRenderer component.
--- Example: singularity_type = entity:getSingularityType()
function Entity:getSingularityType()
    local sr = self.components.singularity_render
    if sr then return sr.type end
    return nil
end

--- Sets this entity's SingularityRenderer effect radius in world units without resizing other components.
--- Clamped to 0-1000000. Does nothing if this entity has no SingularityRenderer component.
--- Example: black_hole:setSingularityRadius(5000)
function Entity:setSingularityRadius(radius)
    local sr = self.components.singularity_render
    if sr then sr.radius = radius end
    return self
end

--- Returns this entity's SingularityRenderer effect radius in world units, or nil if it has no SingularityRenderer component.
--- Example: radius = entity:getSingularityRadius()
function Entity:getSingularityRadius()
    local sr = self.components.singularity_render
    if sr then return sr.radius end
    return nil
end

--- Sets this SingularityRenderer's accretion disk inner radius as a multiple of its core radius.
--- Clamped to 0.05-100. Does nothing if this entity has no SingularityRenderer component.
--- Example: black_hole:setSingularityRingInnerScale(1.15)
function Entity:setSingularityRingInnerScale(scale)
    local sr = self.components.singularity_render
    if sr then sr.ring_inner_scale = scale end
    return self
end

--- Returns this SingularityRenderer's accretion disk inner radius scale, or nil if this entity has no SingularityRenderer component.
--- Example: scale = entity:getSingularityRingInnerScale()
function Entity:getSingularityRingInnerScale()
    local sr = self.components.singularity_render
    if sr then return sr.ring_inner_scale end
    return nil
end

--- Sets this SingularityRenderer's accretion disk outer radius as a multiple of its core radius.
--- Clamped to 0.05-100 and kept at least 0.05 greater than the inner scale.
--- Does nothing if this entity has no SingularityRenderer component.
--- Example: black_hole:setSingularityRingOuterScale(2.5)
function Entity:setSingularityRingOuterScale(scale)
    local sr = self.components.singularity_render
    if sr then sr.ring_outer_scale = scale end
    return self
end

--- Returns this SingularityRenderer's accretion disk outer radius scale, or nil if this entity has no SingularityRenderer component.
--- Example: scale = entity:getSingularityRingOuterScale()
function Entity:getSingularityRingOuterScale()
    local sr = self.components.singularity_render
    if sr then return sr.ring_outer_scale end
    return nil
end

--- Sets this SingularityRenderer's gravitational lensing strength.
--- Clamped to 0-100. Does nothing if this entity has no SingularityRenderer component.
--- Example: black_hole:setSingularityLensingStrength(0.33)
function Entity:setSingularityLensingStrength(strength)
    local sr = self.components.singularity_render
    if sr then sr.lensing_strength = strength end
    return self
end

--- Returns this SingularityRenderer's gravitational lensing strength, or nil if this entity has no SingularityRenderer component.
--- Example: strength = entity:getSingularityLensingStrength()
function Entity:getSingularityLensingStrength()
    local sr = self.components.singularity_render
    if sr then return sr.lensing_strength end
    return nil
end

--- Sets this SingularityRenderer's brightness multiplier for its accretion disk or portal colors.
--- Clamped to 0-100. Does nothing if this entity has no SingularityRenderer component.
--- Example: black_hole:setSingularityBrightness(0.5)
function Entity:setSingularityBrightness(brightness)
    local sr = self.components.singularity_render
    if sr then sr.brightness = brightness end
    return self
end

--- Returns this SingularityRenderer's brightness multiplier, or nil if this entity has no SingularityRenderer component.
--- Example: brightness = entity:getSingularityBrightness()
function Entity:getSingularityBrightness()
    local sr = self.components.singularity_render
    if sr then return sr.brightness end
    return nil
end

--- Sets this SingularityRenderer's glow strength.
--- Clamped to 0-100. Does nothing if this entity has no SingularityRenderer component.
--- Example: black_hole:setSingularityGlowStrength(3.0)
function Entity:setSingularityGlowStrength(strength)
    local sr = self.components.singularity_render
    if sr then sr.glow_strength = strength end
    return self
end

--- Returns this SingularityRenderer's glow strength, or nil if this entity has no SingularityRenderer component.
--- Example: strength = entity:getSingularityGlowStrength()
function Entity:getSingularityGlowStrength()
    local sr = self.components.singularity_render
    if sr then return sr.glow_strength end
    return nil
end

--- Sets this SingularityRenderer's animation rate for accretion disk streaks and wormhole swirl.
--- Clamped to -100 to 100. Does nothing if this entity has no SingularityRenderer component.
--- Example: black_hole:setSingularitySpinSpeed(1.0)
function Entity:setSingularitySpinSpeed(speed)
    local sr = self.components.singularity_render
    if sr then sr.spin_speed = speed end
    return self
end

--- Returns this SingularityRenderer's animation rate, or nil if this entity has no SingularityRenderer component.
--- Example: speed = entity:getSingularitySpinSpeed()
function Entity:getSingularitySpinSpeed()
    local sr = self.components.singularity_render
    if sr then return sr.spin_speed end
    return nil
end
