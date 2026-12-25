-- Name: Nebula Perf Test
-- Description: Development perf repro for nebula cloud rendering. Spawns six fixed-seed nebulae; the player ship starts inside the first one looking across the rest (worst case for cloud overdraw).
-- Type: Development

local seed = 1000
local positions = {
    {0, 0},
    {6000, 2000},
    {-7000, 3000},
    {2000, -8000},
    {-4000, -6000},
    {10000, -3000},
}
for _, pos in ipairs(positions) do
    local nebula = Nebula():setPosition(pos[1], pos[2])
    nebula.components.nebula_renderer.seed = seed
    seed = seed + 1
end

PlayerSpaceship()
    :setTemplate(ST.ATLANTIS)
    :setPosition(-2000, -1000)
    :setRotation(20)
    :setFaction("Human Navy")
    :setCallSign("NebulaPerf")
