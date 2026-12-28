-- Name: Zone + Nebula Demo
-- Description: Development demo for Zone integration with NebulaRenderer and RadarBlock. Shows Zone-distributed clouds, Zone skybox transitions, and Zone-shaped radar obstruction.
-- Type: Development
--
-- Three terrain features are placed in a line ahead of the player.
-- A Zone + NebulaRenderer + RadarBlock entity uses an elongated hexagonal
-- Zone outline. Its clouds fill the Zone instead of its circular radius,
-- its green Zone skybox applies when entering the Zone, and
-- its Zone outline defines the radar obstruction instead of a circle.
-- A regular circular Nebula sits in the middle for comparison.
-- A Zone + RadarBlock entity with no NebulaRenderer shows a polygonal radar
-- obstruction with a shadow behind it.
--
-- Use the GM or Science long-range radar to see the blocked areas and hidden
-- contacts. Fly toward the features to see the Zone skybox override in 3D.
--
-- @script scenario_9X_zone_nebula_demo
-- @license GPLv2

local zone_nebula
local zone_radar

local function reset_player_position(player)
    player:setPosition(-16000, 0)
    player:setRotation(0)
    if player.components.physics then
        player.components.physics.velocity = {0, 0}
    end
end

function init()
    -- Zone + NebulaRenderer + RadarBlock on one entity.
    -- The Zone outline is an elongated hexagon centered on (-8000, 0).
    zone_nebula = Nebula():setRotation(0)
    zone_nebula.components.zone = {}
    zone_nebula
        :setPoints(
            -14000, 0,
            -11000, -3500,
            -5000, -3500,
            -2000, 0,
            -5000, 3500,
            -11000, 3500
        )
        :setColor(80, 255, 120, 200)
        :setFillColor(80, 255, 120, 32)
        :setLabel("Zone Nebula")
        :setLocalSkybox("green", 1500)
    zone_nebula.components.nebula_renderer.seed = 4242
    zone_nebula.components.nebula_renderer.radius = 5000

    -- Regular circular Nebula for comparison.
    local round_nebula = Nebula():setPosition(0, 0):setRotation(0)
    round_nebula.components.nebula_renderer.seed = 4343
    round_nebula.components.nebula_renderer.radius = 5000

    -- Zone + RadarBlock only. The Zone outline replaces the RadarBlock radius
    -- for radar blocking and radar shadow rendering.
    zone_radar = Zone()
        :setPoints(
            4000, 0,
            8000, -4000,
            12000, 0,
            8000, 4000
        )
        :setColor(255, 120, 60, 200)
        :setFillColor(255, 120, 60, 32)
        :setLabel("Zone Radar Block")
    zone_radar.components.radar_block = {
        behind = true,
    }

    local player = PlayerSpaceship()
        :setTemplate(ST.ATLANTIS)
        :setFaction("Human Navy")
        :setCallSign("Zone Demo")
        :setLongRangeRadarRange(30000)
        :setShortRangeRadarRange(5000)
    reset_player_position(player)

    -- Contacts inside and behind the Zone-shaped obstructions should be hidden
    -- from long-range radar while the player is outside them.
    CpuShip()
        :setTemplate(ST.PHOBOS_T3)
        :setFaction("Kraylor")
        :setPosition(-8000, 0)
        :setRotation(180)
        :setCallSign("Inside Zone Nebula")
        :orderIdle()
    CpuShip()
        :setTemplate(ST.PHOBOS_T3)
        :setFaction("Kraylor")
        :setPosition(-3000, 0)
        :setRotation(180)
        :setCallSign("Behind Zone Nebula")
        :orderIdle()
    CpuShip()
        :setTemplate(ST.PHOBOS_T3)
        :setFaction("Kraylor")
        :setPosition(8000, 0)
        :setRotation(180)
        :setCallSign("Inside Zone Radar")
        :orderIdle()
    CpuShip()
        :setTemplate(ST.PHOBOS_T3)
        :setFaction("Kraylor")
        :setPosition(13000, 0)
        :setRotation(180)
        :setCallSign("Behind Zone Radar")
        :orderIdle()

    addGMMessage("Zone + Nebula demo: compare the Zone-shaped clouds and radar shadows with the circular nebula.")
    addGMFunction("Teleport to demo start", function()
        if player and player:isValid() then
            reset_player_position(player)
        end
    end)
    addGMFunction("Toggle Zone Nebula Zone skybox", function()
        local zone = zone_nebula and zone_nebula:isValid() and zone_nebula.components.zone
        if zone then
            zone.skybox = zone.skybox == "green" and "" or "green"
        end
    end)
end

function update(delta)
end
