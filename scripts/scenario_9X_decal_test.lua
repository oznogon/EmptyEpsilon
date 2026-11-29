-- Name: Decal Test
-- Description: Visual test for mesh decals and background skybox layers.
-- Type: Development
--
-- Mesh decals are projected in world space from a mesh UV anchor. The UV
-- coordinates below address visibly exposed surfaces on the Atlantis test
-- mesh. Background skybox layers are drawn over the final skybox in ascending
-- layer order.
--
-- @script scenario_9X_decal_test
-- @author EmptyEpsilon contributors
-- @license GPLv2

function init()
    setDefaultSkybox("default")

    -- Cover every face so at least one layer is visible from any camera angle.
    setBackgroundSkyboxLayer(1, "texture/explosion.png", "back", 0.5, 0.5, 0.15, 0.15, 0.75)
    setBackgroundSkyboxLayer(2, "texture/explosion.png", "left", 0.5, 0.5, 0.15, 0.15, 0.75)
    setBackgroundSkyboxLayer(3, "texture/explosion.png", "front", 0.5, 0.5, 0.15, 0.15, 0.75)
    setBackgroundSkyboxLayer(4, "texture/explosion.png", "right", 0.5, 0.5, 0.15, 0.15, 0.75)
    setBackgroundSkyboxLayer(5, "texture/explosion.png", "top", 0.5, 0.5, 0.15, 0.15, 0.75)
    setBackgroundSkyboxLayer(6, "texture/explosion.png", "bottom", 0.5, 0.5, 0.15, 0.15, 0.75)

    local ship = PlayerSpaceship()
        :setTemplate("Atlantis")
        :setFaction("Human Navy")
        :setPosition(0, 0)

    -- Both textures are opaque so the decals are visible against the hull.
    -- These UVs address top/exposed surfaces on the Atlantis model.
    ship:setDecal(1, "texture/explosion.png", 0.12, 0.62, 20, 20, 0, 1)
    ship:setDecal(2, "texture/explosion.png", 0.62, 0.88, 20, 20, 45, 0.75)

    addGMMessage("Decal test: two mesh decals and two skybox layers are active.")

    addGMFunction("Clear decals", function()
        ship:clearDecal(1)
        ship:clearDecal(2)
        for index = 1, 6 do
            clearBackgroundSkyboxLayer(index)
        end
    end)
    addGMFunction("Restore decals", function()
        ship:setDecal(1, "texture/explosion.png", 0.12, 0.62, 20, 20, 0, 1)
        ship:setDecal(2, "texture/explosion.png", 0.62, 0.88, 20, 20, 45, 0.75)
        local faces = { "back", "left", "front", "right", "top", "bottom" }
        for index, face in ipairs(faces) do
            setBackgroundSkyboxLayer(index, "texture/explosion.png", face, 0.5, 0.5, 0.15, 0.15, 0.75)
        end
    end)
end
