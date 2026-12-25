-- Name: Thruster Test
-- Description: Development scenario for automated engine-thruster screenshots. Holds an Atlantis at full impulse and cycles a CinematicCamera entity through fixed angles.
-- Type: Development

local cam
local elapsed = 0.0
local current_index = -1

-- Camera azimuth (deg, world direction from ship to camera) + elevation.
-- Ship heading is 0 (+X), exhaust points -X, so az=180 is the rear/axial view.
local angles = {
    {az = 180, el = 25},
    {az = 135, el = 25},
    {az = 90, el = 25},
    {az = 45, el = 25},
    {az = 0, el = 25},
    {az = 180, el = 0},
    {az = 180, el = 60},
}
local angle_period = 6.0
local cam_dist = 900.0

function init()
    player = PlayerSpaceship():setFaction("Human Navy"):setTemplate(ST.ATLANTIS)
    player:setPosition(0, 0)
    player:setRotation(0)

    -- Distant nebula behind the ship for the east-facing camera angles:
    -- its billboards must depth-sort behind the nearby thruster plumes.
    local nebula = Nebula():setPosition(6000, 0)
    nebula.components.nebula_renderer.seed = 4242

    cam = createEntity()
    cam.components.transform = {}
    cam:setPosition(-cam_dist, 0)
    cam.components.cinematic_camera = {
        name = "Thruster Cam",
        pitch = 25,
        z_position = 400,
        field_of_view = 60,
    }
    player.components.player_control.main_screen_camera = cam
end

function update(delta)
    elapsed = elapsed + delta

    -- Hold the ship still at full impulse so the cones stay lit.
    player:setPosition(0, 0)
    player:setRotation(0)
    if player.components.physics then
        player.components.physics.velocity = {0, 0}
    end
    if player.components.impulse_engine then
        player.components.impulse_engine.request = 1.0
        player.components.impulse_engine.actual = 1.0
    end
    player:commandMainScreenSetting("camera")

    local index = math.floor(elapsed / angle_period) % #angles
    if index ~= current_index then
        current_index = index
        local a = angles[index + 1]
        local az = math.rad(a.az)
        local el = math.rad(a.el)
        local ox = math.cos(az) * math.cos(el) * cam_dist
        local oy = math.sin(az) * math.cos(el) * cam_dist
        local cam_x, cam_y = ox, oy
        cam:setPosition(cam_x, cam_y)
        cam:setRotation(math.deg(math.atan2(0 - cam_y, 0 - cam_x)))
        cam.components.cinematic_camera.pitch = a.el
        cam.components.cinematic_camera.z_position = math.sin(el) * cam_dist
        print(string.format("[THRUSTERTEST] angle %d az=%.0f el=%.0f cam=(%.0f,%.0f) t=%.1f", index, a.az, a.el, cam_x, cam_y, elapsed))
    end
end
