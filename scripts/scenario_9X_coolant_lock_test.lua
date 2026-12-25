-- Name: Coolant Lock Test
-- Type: Basic
--
-- Description: Temporary verification that coolant max per system cannot be set from Lua.

function init()
    local ship = PlayerSpaceship():setFaction("Human Navy"):setTemplate("Atlantis"):setPosition(0, 0)
    print("COOLANT_TEST max_before=" .. tostring(ship.components.coolant.max))
    local assign_ok, assign_err = pcall(function()
        ship.components.coolant.max_coolant_per_system = 10000
    end)
    print("COOLANT_TEST assign_ok=" .. tostring(assign_ok) .. " err=" .. tostring(assign_err))
    local read_ok, read_val = pcall(function()
        return ship.components.coolant.max_coolant_per_system
    end)
    print("COOLANT_TEST read_ok=" .. tostring(read_ok) .. " val=" .. tostring(read_val))
    ship:setMaxCoolant(20)
    print("COOLANT_TEST max_after_setMaxCoolant20=" .. tostring(ship:getMaxCoolant()))
end

function update(delta)
end
