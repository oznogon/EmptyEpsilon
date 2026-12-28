-- Name: Singularity Renderer Test
-- Description: Development scenario for visually checking singularity lensing, depth, portals, and transparent-vs-opaque viewport compositing.
-- Type: Development
--
-- Requires the `singularity_shader=1` preference. Run windowed with
-- `multimonitor=2 fullscreen=0` to exercise multiple window/render contexts.
--
-- @script scenario_9X_singularity_render_test
-- @license GPLv2

local black_hole
local worm_hole
local target_station

local function set_camera(entity)
    if player and player:isValid() and cam and cam:isValid() then
        player.components.player_control.main_screen_camera = cam
    end
end

function init()
    setDefaultSkybox("default")

    player = PlayerSpaceship()
        :setFaction("Human Navy")
        :setTemplate(ST.ATLANTIS)
        :setPosition(0, -12000)
        :setRotation(90)

    cam = createEntity()
    cam.components.transform = {}
    cam:setPosition(0, -14000)
    cam:setRotation(90)
    cam.components.cinematic_camera = {
        name = "Singularity Test Camera",
        pitch = 35,
        z_position = 5000,
        field_of_view = 70,
    }
    set_camera()

    black_hole = BlackHole():setPosition(0, 0)
    black_hole.components.singularity_render.radius = 5000
    black_hole.components.singularity_render.spin_speed = 1.0

    worm_hole = WormHole():setPosition(7000, 1500)
    worm_hole:setTeleporterTarget(18000, 4000)

    target_station = SpaceStation()
        :setTemplate(ST.SMALL_STATION)
        :setFaction("Human Navy")
        :setPosition(18000, 4000)
        :setCallSign("Portal Target")

    -- A near occluder to verify depth is interpreted consistently across
    -- render-list distance buckets.
    SpaceStation()
        :setTemplate(ST.SMALL_STATION)
        :setFaction("Kraylor")
        :setPosition(-1500, -2500)
        :setCallSign("Near Occluder")

    -- A distant object creates a second render bucket.
    CpuShip()
        :setTemplate(ST.PHOBOS_T3)
        :setFaction("Kraylor")
        :setPosition(0, 30000)
        :orderIdle()
        :setCallSign("Distant Bucket")

    -- Planets with cached ring profiles: one shared profile and one distinct.
    Planet()
        :setPosition(-5000, 5000)
        :setPlanetRadius(1500)
        :setPlanetRingEnabled(true)
        :setPlanetRingColor(0.7, 0.54, 0.32)
        :setPlanetRingRelativeRadius(1.4)
        :setPlanetRingWidth(1200)
        :setPlanetRingBandFrequency(0.4)
        :setPlanetRingBandContrast(0.65)
        :setPlanetRingGaps(0.5)
        :setPlanetRingOpacity(0.85)
    Planet()
        :setPosition(-8000, 8000)
        :setPlanetRadius(1200)
        :setPlanetRingEnabled(true)
        :setPlanetRingColor(0.4, 0.6, 0.9)
        :setPlanetRingRelativeRadius(1.6)
        :setPlanetRingWidth(900)
        :setPlanetRingBandFrequency(0.4)
        :setPlanetRingBandContrast(0.65)
        :setPlanetRingGaps(0.5)
        :setPlanetRingOpacity(0.85)
    Planet()
        :setPosition(-2000, 8000)
        :setPlanetRadius(1200)
        :setPlanetRingEnabled(true)
        :setPlanetRingColor(0.8, 0.4, 0.2)
        :setPlanetRingRelativeRadius(1.3)
        :setPlanetRingWidth(800)
        :setPlanetRingBandFrequency(0.7)
        :setPlanetRingBandContrast(0.8)
        :setPlanetRingGaps(0.2)
        :setPlanetRingOpacity(0.7)

    addGMMessage("Singularity test: enable shader-based singularities; inspect lensing, occlusion, and portal face.")
    addGMFunction("Move wormhole target", function()
        if worm_hole and worm_hole:isValid() then
            local target = worm_hole:getTeleporterTarget()
            worm_hole:setTeleporterTarget((target or 18000) + 3000, 4000)
        end
    end)
    addGMFunction("Toggle black hole size", function()
        if black_hole and black_hole:isValid() then
            local sr = black_hole.components.singularity_render
            sr.radius = sr.radius > 6000 and 5000 or 9000
        end
    end)
    addGMFunction("Toggle camera target", function()
        if cam and cam:isValid() and target_station and target_station:isValid() then
            local x, y = target_station:getPosition()
            cam:setPosition(x, y - 8000)
            cam:setRotation(90)
        end
    end)
end

function update(delta)
    if player and player:isValid() then
        player:commandMainScreenSetting("camera")
    end
end
